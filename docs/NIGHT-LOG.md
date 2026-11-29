# Night log

What was tried on the level-1 problem, and what came out of it.

## Where the game gets to

With `WII_RECOMP_AUTOSTART=1` the game plays the language, title, file and name screens, the lab, the office,
the night cutscenes and the pile line art, all matching the reference video. After the pile line art it shows
a night-sky picture with the cart HUD ("0M") instead of the cart cutscene and the "Hold A to accelerate" page
that follow in the reference. The picture then stays the same for minutes, with the game's main thread busy
(about 20 ms a frame) and no waits.

## Tried, and ruled out

- Projection, viewport and depth range of the frozen scene are normal (frame dump, all draws).
- Pressing A, B, 1, 2, up, down and shaking the Nunchuk in the scene changes nothing.
- No upstream commits are missing (Zontex/wii-recomp master is our base).
- The disc log (`WII_RECOMP_DISC_LOG=1`) shows no disc read after the pile art except the video stream, so the
  level's data isn't being read at that point. Next thing to find is what the game expects to load there.

## Audio crackle

The sound ring runs dry for 0.3 to 8 seconds now and then. When it happens the game hasn't answered the audio
interrupt: once with interrupts switched off in the guest, once with them on while the main thread was busy.
The runtime now prints the state and a thread list when this happens (`audio: the game left the interrupt unanswered`).
It is not a ring size problem: a larger ring only delays the silence.

## Fresh-profile test
A brand-new profile (no old save) follows the same path: lab, office, night cutscenes, pile art, then the same frozen space scene (0 M). The old save is NOT the cause. Name entry works via pipe pointer+hold a (OK at 0.60 0.60). WII_RECOMP_AUTOSTART=2 stops the script at the name screen for such tests.

## Space scene thread dump
In the frozen scene the main thread (805aa198) is always running guest code (about 19.5 ms of each 24 ms frame, pc in different functions each sample, all under 800a4a54 -> 80093100). The three other threads (806d6e00, 805a6db0, 805a63a0) are all waiting (state 4) and never wake. So the game is not blocked: the main loop runs but the world does not advance, and the helper/loader threads sleep. Next: find which message queue or semaphore those threads wait on.

## Waiting threads and timer
The loader thread (806d6e00) sleeps on semaphore 80613148, which a periodic OS alarm (handler 804251b4) signals; thread 805a63a0 sleeps on 805a66bc. The thread dump now prints each thread's wait queue and the decrementer. The decrementer keeps firing (values stay negative and change), so the timer works. The main thread never queues the level load (no RGH.BF reads), so the cause is in the guest's own state, not a missing interrupt. Next: trace writes to semaphore/queue 805a66bc and the function around 800a4a54.

## The space scene is live, not hung
Peeking the two worker alarms showed their fire times moving on (they re-arm about every 0.1 s), so the sleeping threads are woken normally. In the space scene the aim crosshair follows the pointer, and pressing 2/B/Z/C opens a look-around/photo screen with a Back button, so input and game logic work. What does not move is the world (stars, Earth, 0 M counter), whatever A, B, stick or roll do. So the open question is why the game starts this scene instead of the cart cutscene and street, not a blocked thread. Next: compare the guest's chapter/level id (what the game loads after the pile art) with the reference.

## Disc check
nodtool verify of the user's RVZ matches Redump (CRC32 7eacb590, SHA-1 d5ad34b7...) for Rabbids Go Home (Europe) (Rev 1). The image is intact, so a damaged or incomplete disc is not the cause.

- Disc reads: no zero-filled reads outside files; ~1850 reads per run, nearly all sound-stream after pile art. Level data is never requested, so the game picks the space scene by its own state, not by missing data. READ_DIR -101 at boot is a file-vs-folder probe (by design). Still open.

- Bink: the 2526-frame cutscene video (office, night, cart) is read to its end and plays correctly (t=215-326 s). Level data (RGH.BF) is all loaded before it. After the video the game shows the cart HUD (0 M) with no 'Hold A' splash, in a world that barely moves (A held 60 s shifts it a few pixels). View matrices are valid rotations (camera tilted ~69 deg), no NaNs in 9400 draws/frame. Not a hang and not missing data; suspect level start state (missing splash/start trigger) or physics/camera. Added position-matrix to GX frame dump.

- Checklist pass: level files all present (RGH.BF 1.05 GB, bik, sns, elf, rso); no read lands outside a file and none is left pending after the pile art; the game thread is running, not waiting. Autostart=3 (no A after the lab shake loop) stays in the lab, so the lab ends only on an A press at ~192 s; the cutscenes still play, then the space scene with the cart HUD and no 'Hold A' splash. Rendering (matrices, no NaN) looks sane; the problem is game state, not data or textures.

- Retail ELF symbols (LynWiiRetail.elf has 22944): the stuck-looking main thread is not waiting; its stack is main -> OneFrame(ViD) -> RenderEngineAllViews -> RenderViewport -> RenderScene -> NormalRender -> RenderPass -> RLS_Render -> K3D_geometric::Render -> DrawElement(s) -> DrawElementGeometry -> WGL_DrawLevel_Template -> GXCallDisplayList. So it is drawing the LEVEL mesh (thousands of short strips) every frame. The '0 M' HUD is the metric version of the cart HUD ('0 Ft' in the US reference), so this may well be the real cart level seen with a wrong camera (looking up ~69 deg at the sky dome) and black/untextured terrain. Timer/IO threads wait on DvdErrorCheck/stream alarms as designed. Next: find why the camera looks up and why terrain materials draw black (WGL_StartLevel_SetUV path).

- Checked emit.py paired-single and scalar float maths (ps_sum0/1, muls0/1, madds0/1, merge, sel, msub/nmadd/nmsub, fmadds family, frsqrte/fres as exact 1/sqrt, 1/x): formulas match the PowerPC manual, so no wrong float op found there. Camera/TEV state dump and pitch/lighting-off forcing are still to do.

- Terrain/camera check in the stuck scene (frame dump, 9406 draws): texture addresses, TEV stages, konst/material colours and position matrices all vary per draw (14 stage-0 variants, 76 matrices, many textures), so state is not stuck or zeroed. Position matrices are valid rotations. The only odd number is the projection y scale being negative (-1.4617, x scale 0.8222 = cot/aspect), which the shared viewport sign convention may already absorb; unverified. The screenshot is a coherent night-side Earth with city lights, a glowing atmosphere rim and two white blobs, and the '0 M' cart HUD: it looks like real fall-to-Earth content with black slab meshes, not garbage. The 'Hold A to accelerate' splash from the reference never appears, so the game is on a different branch/state than the reference. Nunchuk rest values are (0,0,+1g) and do not affect it.

- Fast-path attempt: WII_RECOMP_SPEED=N (interrupts.c, diag.c) runs the game clock N times faster. Result: at 2x the lab is reached at the same wall time as at 1x, and at 4x the autostart script gets ahead of the game (wrong screens). The boot is bound by guest code per frame (lab frames: ~35 ms of guest code per 44 ms frame in game time), not by clock waits, so a faster clock does not shorten it. A real RAM/register snapshot is the way to get to seconds; not built yet. Projection y scale: viewport height is already negative in the Vulkan backend (gx_vulkan.c header), so the sign is probably absorbed; not flipped for lack of a quick test loop.

## Call trace of the world loader
Built with WII_RECOMP_EMIT_TRACE on WOR_Load*/Preload*/Flush and K3D_Bink*. In the first 200 s (to the lab) only WOR_IsLoading ran (1160 calls); no WOR_LoadList/Group or Bink call. Next: trace past the cutscene (needs TRACE_FROM beyond the 4000-call cap).

Second trace run: the rebuild kept the old trace list (WOR_IsLoading still traced, 4000-call cap filled by it), so the cutscene-to-level window was not captured. Callers 809e6c58/809e6e18 poll WOR_IsLoading every frame in the stuck scene. Next: force a full regenerate of the traced functions.

Sixth note: Dolphin is not installed locally (searched C:, D:, F:). A reference run needs a portable download and a manual or scripted run to level 1; not done yet. Bypass test (force the next level state) still open; needs the level/cart game-mode object, found via the traced WOR_IsLoading callers 809e6c58/809e6e18.

## Dolphin reference (found at Documents\Emulatori\dolphin-2609b-x64)
Ran the RVZ in Dolphin with a separate user dir (rabbids-tmp\dolphin-user) and scripted mouse input (left click = A, middle click = shake). Dolphin with a fresh profile reaches the alley with the 0 M HUD: lab (shake + A) -> moon -> cart/rabbits cutscene -> line-art pile -> rabbit band at the cart (3D) -> dim alley. Dolphin showed no file/name screens on the way (no save). Ours goes from the pile art to an Earth/space scene with no level load. Contact sheet: rabbids-tmp\dlsheet.png (not committed). Next: read the game state in Dolphin's debugger and compare with ours at the pile-art end.

## Autostart mode 4 (A every 8 s throughout)
Added WII_RECOMP_AUTOSTART=4. Result: our run shows the same cutscenes as Dolphin up to and including the 3D rabbit band at the cart, then the Earth-like scene with 0 M where Dolphin shows the dim alley. So the cutscene chain is not the break; the level itself (cart physics or camera) starts wrong right after the band cutscene. Next: dump the cart/camera objects per frame at level start.

## Dolphin dense-capture attempt
A second Dolphin run stopped at the title screen (Press A and B together): the first run had created a profile in rabbids-tmp\dolphin-user, so the flow now includes the title and file screens and my click script (made for the first run) did not get through. Delete rabbids-tmp\dolphin-user\Wii to get the profile-less flow back, or extend the script (A+B at the title). Idea for the break at level start: ours shows an Earth-like scene with 0 M; check with a dense capture whether Dolphin briefly shows the same scene (a fall/intro) before the alley.

## Key finding: the level is not frozen, it is rendered wrongly
Dense Dolphin capture (clean profile, Italian): after the band cutscene the alley appears and stays static with 0 M and a small rabbit with an orange ring above it until A is held (Painter Rabbid prompt). Our 'Earth scene' has the same HUD, rabbit position and orange ring at the same screen spot, so the game state is right: it is the alley with world geometry drawn wrongly (ground black, tall curved shapes). The bug is in GX drawing of the level meshes (WGL_DrawLevel_Template display lists), not in the game logic. Suspects: vertex formats (position format/fraction bits, the 'vertex format 6600 3' FIFO oddity), index/array strides, texgen, normals. Dolphin script notes: pointer aim y needs about +0.05 and x clamps near the right edge; Dolphin shots in rabbids-tmp\dr_*.png (not committed).

Side-by-side (rabbids-tmp\cmp.png): Dolphin shows the alley with ground, fences and the rabbit with the cart at screen centre; ours shows a night sky with an Earth-like limb and no rabbit. HUD and reticle ring match. The earlier call traces were not applied because the title code lives in RGWX41.wrd and I had only copied the exe: copy games\RGWX41.wrd to dist\RabbitsGone after each rebuild. Next: rebuild with WII_RECOMP_EMIT_TRACE on the level loaders and the frustum/visibility code, run with the wrd copied, and check whether the alley world is loaded but culled, or a different (sky) world is loaded.

Third loader trace (fresh wrd copied, mode 4, 330 s): none of WOR_LoadList/LoadGroup/LoadListMask/LoadGroupMask/Preload/LoadCancel were called; only K3D_Bink (800abe20) twice. So the alley world is not loaded by the WOR_Load* entry points we traced (or they run through a path that skips debug_trace_call). Next: trace WOR_LoadList_C/LoadGroup_C (the _C variants at 8016ac24/8016ad28/8016af4c) and the K3D world-open functions, and dump which meshes the 9406 draws belong to.

Wake-up 13:00: In the stuck scene the guest camera/frustum block at 805a6c88 (copied by ComputeSectorVisibility 802919dc) is static within a run but differs between runs (plane distance -9986 in one run, -49722 in another), so the scene camera is far away (tens of thousands of units) and the value depends on timing. Holding A for 30 s (pipe 'hold a') does not change it. One run also ended with a guest panic 'K3D_init_WII.cpp line 2769: queue overflow' from BPCallback (80338ebc) after a stalled main thread. The 37 s first frame is the boot (module link), not the level; it is the fast-boot target. Next: find what writes the camera block (watch 805a6c88 writers), and which sector list ComputeSectorVisibility marks visible.

Wake-up 13:25: traced the camera setters. In a whole run (to the stuck scene) K3D_BasicCamera::SetMatrix(Matrix44) ran 19 times (ViD::pu8_ViewLoad and WOR callback at boot) and SetMatrix(TrMatrix) once, from the script call CAM_ViewMatrixSet_C (80121420), and nothing after it; CameraInterpEvent_Play never ran. WOR::p_Callback_LoadWorld ran only 3 times, all in the first second after boot, so no world is loaded after the lab: the 'Earth' picture is a world that was already resident, seen through the level camera. ViD::b_LoadList_HasAsync (the real WOR_IsLoading) returns 0 in the stuck scene (list pointer 806db15c is 0), so the game is not waiting for a load, it never asks for the alley world. Next: find the script/AI call that should request the level world after the band cutscene (WOR_LoadList/LoadGroup callers are never reached), i.e. the AI function that runs when the cutscene ends; compare with Dolphin via its debugger breakpoints on WOR_LoadList (8016ac4c).

Wake-up 13:45 (audio): an unmuted run to the cart cutscene had dry-outs at seconds 156-177 (up to 0.48 s of silence: the game stalls for that long while the cutscene loads, longer than the 200 ms ring ceiling). Raised the ring target to start at 150 ms and climb to 400 ms. Same run now: no dry-outs after the first second (run19). Cost: up to 0.4 s of sound delay only after a dry-out.

Wake-up 13:55: CORRECTION of the two entries above. (1) 805a6c88 holds frustum planes (the d of -9986/-49722 is the far plane, which differs per run), not a far-away camera, and (2) worlds ARE loaded after the lab: tracing the three LOA callbacks (WOG 801e64d0, WOL 801e6240, WOR 801693d4; remember to copy games\RGWX41.wrd to dist after a rebuild or the trace stays empty) shows loads at about 0, 31, 105 and 199 s into the run, the last one a batch of 7 world lists plus 17 worlds on thread 80f18200, which is the level load. So the level world is requested and loaded; what is wrong is what is visible/drawn. The camera set by CAM_ViewMatrixSet_C has rotation only (y axis 0.009,0.925,-0.38, about 22 deg pitch; translation row 0). The stuck frame's draws are 9406 small 3-5 vertex strips with CMPR 128x32 textures at view-space depth about 1200. Next: find which world the camera sits in (K3D visibility sector lists) and whether the level worlds are marked active/visible.

## 14:40
Renderer optimizations are not the cause of the wrong level picture (same scene with them off). Game time is not frozen: the engine clock at 806c35a0..806c35b8 advances between peeks 5 s apart (about 301 to 306 s). So the simulation runs and the scene is drawn wrongly or is a real state we don't leave. Next: log the level state object and compare with Dolphin.

## 14:50
Named the guest stack: __start -> main -> ViD::OneFrame (call at 80093100 is ViD::Render, 800a4960). So the thread sampled in the stuck scene is simply in the per-frame render step; the main loop runs normally. Next: dump the ViD mode/state fields each frame in ours and Dolphin (Memory view at the ViD object, r13-25900 = 806d9144) and diff.

## 14:55
806d9144 points to 8052e590, which is a table of function pointers (loader/ViD callbacks), not state data. State fields must be found through the callers instead: next trace the writers of the level-mode value read by ViD::OneFrame (800 92bcc) rather than dumping this table.

## 15:10
ViD::OneFrame (f_80092e4c in part0012.c) per-frame stages: Reinit 800938c4, TIM_UpdateBeforeFrame, TXT::OneFrame, SLib::BeforeEngine, VID_MailManager::Tick, VID_ReplaySystem::Update, SCR_ComUpdate 80102070, ViD::CallCallback x2 (801 59fbc, 800973ec), SN::OneFrame, EVE::ApplyEffects, ViD::Render. Game flow is script driven (SCR_ComUpdate) plus VID_MailManager, so the missing level step is most likely a script command or mail that never fires. Next: trace SCR_ComUpdate's command dispatch and VID_MailManager mails around the pile art vs. the Earth scene.

## 15:30
SCR_ComUpdate only handles script link ids (SCR_ComLinkIDIsValid, memset, free): it is housekeeping, not the flow driver. The game logic is an in-game script VM: script-callable natives have the signature name__FPUl (args in a ulong array) with _C variants doing the work (e.g. CAM_ViewMatrixSet_C, WOR_IsLoading_C). Plan: trace the call order of the WOR_/CAM_/GAM_ natives between the pile art and the Earth scene (via WII_RECOMP_EMIT_TRACE on the *__FPUl thunks) to see which native the script reaches last in ours versus Dolphin.

## 15:25
Traced all WOR_/CAM_/MGM_/SAV_/MSSG_ *__FPUl script thunks for a full 340 s run (needs WII_RECOMP_CONTROL=wii too, else the fifo-breakpoint build holds at breakpoint 1 and prints nothing). Only SAV_UnvalidateEx_C (3 calls, ~every 25 s, saving) ran; no CAM/WOR/MGM/MSSG thunk ever fired, even though CAM_ViewMatrixSet_C and WOR_IsLoading_C do run. So script natives are reached through the _C functions directly, not the thunks. Next: trace the *_C natives (CAM_, WOR_, MSSG_, MGM_, GAM_) instead.

## 15:45
Traced the *_C natives of WOR/CAM/MGM/MSSG/GAM for a full run. Order of first calls: MGM_SetActive, WOR_LoadGroup (once, at start), MGM menu pages and properties (6 s), WOR_BackColorSet/MGM_PopPage/WOR_IsLoading/WOR_GetKey (12 s), then WOR_FlushList + CAM_ViewMatrixSet + CAM_ViewFocalSet once (37 s, the level start). After that NONE of these natives is called again: the level script runs past the camera set and then waits or loops on something else. Level data is loaded by that single group load, so the script after CAM_ViewFocalSet is where ours differs from Dolphin. Next: trace OBJ_/ACT_/EVE_/TIME_/SND_ natives after 37 s to see what the script polls (candidate: a wait on an animation/event/sound end).

## 16:05
Traced EVE/TIME/SND/TRG/DIAL/TXT/NAV/COB *_C natives for a full run (429 calls). Script activity ends early: DIAL_IsNull and SND_Play/SND_InstanceIsPlaying last at ~80 s after start, TIME_SetFactor last ~80 s, TIME_GetDT_C only 150 calls in 250 s (about one every 1.6 s, so it is not a per-frame script). No EVE/TRG/NAV/COB native ever runs. After the level camera is set (37 s) the script VM executes nothing that touches sound, dialog, time or events: the gameplay script is either not started or blocked before its first native. Already covered from the coordinator list: _C hooks done (WOR/CAM/MGM/MSSG/GAM, plus these); WOR_IsLoading_C returns 0. Next: find the script start/scheduler (SCR_ functions that run the script VM per frame) and check why the level script never begins.

## 16:30
Traced every magma::Action*::Execute (the Flash-like UI action system, 637 calls). Activity ends ~141 s after the first call (ActionCheckNGo 80-139 s, GotoKeyFrame 1-77 s, DoInScript to 141 s, SetButtonState once at 55 s), i.e. at the end of the menu/pile-art, long before the level scene at ~300 s run time. So in the level neither script natives nor UI actions run: the level logic is plain C++ object/AI update code (OBJ/ACT/COB/NAV) or the level never gets past its first object update. The magma UI also has no HUD action after 141 s, yet the HUD (cart icon, 0 M) is visible: the HUD is static, drawn from the last UI state. Next: sample which engine objects are updated per frame in the level (OBJ/ACT update functions) and whether the cart object runs its AI.

## 17:00
Added WII_RECOMP_TRACE_TALLY=1 (debug.c): traced functions are counted and printed as 'tally addr=count ...' every 10 game seconds, so busy functions can be traced without the 4000-line cap (many printed lines also slow the game until it panics with the K3D queue overflow). Result: ACT::BeforeApply (800b14b8) runs about 70 times a second all through the menu and level; OBJ::UpdateDisplayMatrix runs hundreds of thousands of times; COB::ProcessGeom stops at 77 calls; and DYN::ComputePosAfterDt/ComputeSpeedAfterDt (the physics step) start only in the last part of the run (about 115 per 10 s, i.e. about two per frame), which is when the level scene is on screen. So physics of one or two bodies does run in the stuck scene: the engine is simulating, probably the falling cart, and the picture may be the start of a fall that moves very slowly or whose camera is wrong. Next: peek the dynamic body's position over time (DYN object speed/pos) to see whether it changes.

## 17:25
Rebuilt dist without trace hooks (a trace build prints each call and panics with the queue overflow when the call lines slow the game, which also killed one run). Four screenshots 50 s apart in the stuck scene differ by only about 850 pixels (of 920,000) and only above the HUD region edges, so the scene is practically static for minutes although the physics step runs: the falling body is not moving the camera, or the camera is not following it. Next: log DYN::ComputePosAfterDt args (object, dt) and the body position per tally to see whether dt is 0.

## 17:55
CAM_ViewMatrixSet_C/ViewFocalSet_C are NOT called once: with the 4000-line cap lifted per address, module code at 80aeb47c/80aeb48c calls them every frame from 43 s to at least 135 s after the first call (1999 each, cap), with r3=0 and r4=80e5d440 (matrix source) / 80e52570 (focal source). An earlier call from 80adfc90 (r4 80dc0aa0) happens once at the start. The code at 80ae.... is in a loaded module (not the main DOL), i.e. the per-frame camera script runs and passes an object whose memory (80e5d440) looks like a table of 0x30-byte property records pointing to 817f.... data, not a normal OBJ. Next: find which function in 80aeb... owns that call (the module symbol map / dump of the callers around 80aeb47c) and what it feeds in as the camera object; the up-looking matrix is whatever that object resolves to.

## 18:20
The per-frame camera caller at 80aeb47c is not in the main-DOL translation (no f_80aeb... in cold/part*.c): it belongs to the run-time loaded module translated into generated/m0_*.c (modules.c links it; kinds of relocation are in modules.h). The pointer it passes to CAM_ViewMatrixSet_C (80e5d440) holds a table of 0x30-byte records, not an object, so a wrong module relocation or import (a data address resolved to the wrong symbol or section) is a strong candidate for the wrong level picture. Next: dump the module's relocation list for the camera function (offsets near the call) and check each against the module's section table; compare the resolved value with what Dolphin's loader gives (look up the REL import/relocation tables in the file).

## 16:50
Ran with WII_RECOMP_NO_MODULES=all (module code interpreted instead of translated; the only module is Ai2CppWiiFinal, 19915 native functions). The game then cycles name screen -> title screen at a very different pace (frame 115200 by 569 s), so the autostart script no longer lines up with it and the run reaches no level. Inconclusive as a translation-vs-guest test; a fair test needs a pipe-driven walk to the level, not the timed autostart. Dolphin comparison of guest state still to do.

## 17:10
The per-frame camera call is a compiled script function (module offset 27b214): it calls import 601 (gets the script's argument slot, 80e5d440, a transient that is empty between calls), CAM_ViewMatrixSet_C(0, slot) and CAM_ViewFocalSet_C. The matrix it hands over (traced: debug.c now prints the 12 words at the pointer when 801213d0 is traced) is the same on every frame: rotation near identity (pitch about 0.05) and translation 0, so the camera sits at the world origin looking forward: the sky/planet picture is simply what you see from there. So the camera script keeps running with its start-up matrix and the script that moves the camera to the alley never takes over. Script functions are found by a hash switch (module f_c00fedbc, hash -> function, 27b214 is one of its targets). Next: trace f_c00fedbc to list which script hashes are ever looked up per frame and which ones stop, to find the script that should follow the cutscene.

## 17:45
Scripts are loaded and applied, but their rules do not run. Hash lookups (SCR::p_Callback_LoadFunction resolving script functions via module f_c00fedbc) happen in bursts at loads only (324 in the run; the camera script 7b000700 is resolved early, at about 15 s, so the per-frame camera call is a leftover of an early script, not the level's). Tally of the script engine: SCR::Apply (80116004) and SCR::ApplyProcessRules (801163e4) run all the time (about 470 per second, 1500 per second once the level scene shows), but SCR_u32_Run (80115d34, the call that executes a rule) ran only 9095 times in the whole run and none after about 2 minutes; SCR_TaskAdd_C (80136974) and SCR_TaskChangeState (8013583c) never run; SCR_CallTrack 176 times, SCR_TrackChange_C 5, SCR_b_CheckMetaWait 2. So the script objects exist and are applied each frame but every rule's condition stays false (or scripts wait on a signal/state that never arrives), and no task is ever created for the level. Next: find what ApplyProcessRules tests before calling SCR_u32_Run (rule state, wait counters, signals) and dump those fields for the level's script objects.

## 18:10
Correction to 17:45: SCR_u32_Run is not dead. A trace of calls 8800 to 12800 (about 200 s into the run) shows it called from ApplyAlways (80116298) for the same 12 script objects in a cycle (80de3e14, 80deedc4, 80deef68, 80cdf7dc, 80ddeff4, 80de54f8, 80de21e8, 80de23e0, 80de35e0, 80de3d6c, ...), one cycle every ~85 ms, r4 = 0. So the always-rules run, and the earlier tally lines only appeared in bursts because it prints from inside a traced call. What never happens is the level's own flow: no SCR_TaskAdd_C, no SCR_TaskChangeState, and the EVE/TRG/NAV natives never run. ApplyProcessRules (801163e4) only starts a rule whose flag word (rule+0) has bit 0 set; bit 1 (value 2) holds it waiting. Next: dump the rule tables (SCR+220, 0x10-byte entries: flags, owner, ...) of one of those 12 objects and look at which rules have bit 0 clear forever, and which signal/trigger should set them.

## 18:40 - Script objects do exist
A first-sight print in SCR::Apply (80116004) lists 86+ distinct script objects, created in bursts as the worlds load (many at the level load). So the earlier theory that the level's scripts are never created is wrong; they exist but their rules never start. Names are not at object+8 for these (empty), so the next step is finding the name field and the rule flags of the level objects (flags 0x4f/0xf/0x3 at +4).

## 18:00 - Script object layout
Objects (vtable 8052dd38) hold: +4 flags (0xf/0x3), +24 a pointer into module/data (e.g. 80dc0a04, probably the name or class), +32 a rule table (817fd2e0 / 817f52c0), +36/+40 function tables, +200 rule array (817f7548..), +204 a pointer to ~90xxxxxx (script bytecode?). Next: peek +24 and +32 targets to read names and rule flags of the level objects, then find which rule should start.

## 18:10 - Script objects have no text names
The +24 pointer of each script object leads to a class-info struct (binary, not a string); +200 is a rule array whose first words are 0, a count (1..0x61) and byte sizes. Objects are identified by hash, so names must come from the class/hash tables, not strings. Next: match the object classes against the module's hash switch (f_c00fedbc) and the ELF symbol names for the level (WOR/MGM/GAM), and watch which class's rules have bit 0 set.

## 18:30 - Sound completion is not the blocker
Traced SND_Play_C / SND_PlayOnBoneWithSnk_C / SND_InstanceRqPlay / IsAlive / IsPlaying. Sounds play all the time in the stuck scene (SND_Play_C 428 calls, bone sounds 307 in a run, a repeating event set 0x1d..0x20 from caller 801f3058, so animations are running). SND_InstanceIsPlaying_C is polled ~30 times a second with ids 0 and -1 (invalid) from module code 8086a950 / 80890404, which counts as not playing, not as waiting. So a cutscene waiting on a sound that never ends is unlikely. Back to the level-load question: WOR_LoadGroup is called once at start; next, find which script/native should load the alley world after the band cutscene.

## 18:45 - World loads all happen in the first 30 seconds
Traced WOR_LoadGroup_C/LoadList/LoadGroupMask/FlushList/Reinit/IsLoading over a full run: LoadGroup(2510148f) at boot, LoadGroup(25100920) 13 s later, FlushList 15 s after that, and nothing after (IsLoading polled 485 times by each of 809e6c58 and 809e6e18, all in that window). So the level world is already loaded before the pile art and the cutscenes; no further world load is expected. The missing step is in script activation after the cutscene (objects exist, no task starts). Next: log the first call of every module native import after the cutscene to see which natives the stuck phase calls and which never run.

## 19:00 - First-call timeline (WII_RECOMP_FIRST_CALLS=1)
New debug switch: every function entered through the dispatcher is printed once with the time. A 330 s run gives 2539 functions and nothing new after about 252 s of that clock, though the stuck scene shows from about 290 s. The tail: ViD LoadList (level data, SKL/K3D loads, SCR/SNK destroy and recreate), WOR_FlushList, SCR_MainActorClear, SCR_InitMetaWait, CAM_ViewMatrixSet_C/FocalSet (from module 80adfc74), then SAV_* (IsFirstBoot, GetSlotDataEx, ValidateEx), RVL_BootUpFlow, a magma menu (RectShape, ActionGotoFrameIndex/Stop/SetStringText, SCR_wstring2int) and a stream stop at the end. No cart, rabbit, trigger or track natives ever appear. So the level scripts are not started by anything after the SAV and menu step. Next: look at what ran just before the last new function (SAV/magma menu page) and which result (save slot choice or menu answer) the game waits for.

## 19:15 - Upstream ROADMAP compared with our stuck level
Read Zontex/wii-recomp ROADMAP.md. Items still open upstream that could plausibly matter here: (3) exact floating-point behaviour for every instruction form, (3) self-modifying code to the interpreter, (6) SRAM/clock and region/language from SYSCONF, (7) NAND semantics (the game runs SAV_IsFirstBoot/SAV_ValidateEx/RVL_BootUpFlow right before the stuck scene), (4a) real FIFO behaviour with tokens/draw-done timing, (10) REL modules (ours are translated; NO_MODULES test was inconclusive). Already used from the toolkit: gap counter (only ctl.0x14/0x18 speaker and hw.framebuffer_addresses seen, none blocking), FRAME_LOG, record/GX_INSPECT. Next candidates, in order: (a) check the language/region the game reads (TXT_LangSet_C/GetLang ran at 232 s) and SAV slot results against SYSCONF, (b) the float differential test over fres/frsqrte/ps_* edge cases, (c) log SAV_* return values and what the following script does with them.

## 19:30 - Float differential test does not build on Windows
The upstream CPU differential harness (test_recomp_differential.py) fails to compile on this machine (clang link step with interp.c/quantized.c), so exact-float checks have not been run. Next: make it build here (see the linker error) and run the ps_*/fres/frsqrte cases, then log SAV_* results.

## 19:45 - Why the differential test fails
On Windows it also lacks sys/mman.h (needs -Irecomp/runtime/win); past that, test/c/differential.c still defines its own 'Cpu cpu;' global, which clashes with the runtime's cpu macro (fixed host-state address in guest_memory.h). So the harness is out of date with the fixed-address memory window upstream, on every platform probably. Not worth repairing now; float checks go through targeted guest-code probes instead.

## 18:50 - aurora and Wiicompiled references
Wiicompiled translator README: nothing new (recursive discovery, function-map seeding, SDA bases explicit, unsupported ops fail). Aurora (MIT, WebGPU GX layer for source ports): useful only as a GX-semantics reference (projection/viewport depth, TEV, pipeline cache); no code reused, so no credit needed. Neither explains the silent level script, which is a guest-state problem upstream of rendering.

## 18:55 - More references (NWiiRecomp, DolRecomp, Doll Recomp)
Not used. NWiiRecomp was judged older/unrelated earlier; DolRecomp is CPU-only (no runtime, so no SAV/NAND/SYSCONF/IOS to compare); Doll Recomp is a companion for video/audio/IO with nothing specific to our silent level script. No code copied. The latest run log shows only speaker gaps, no NAND/SAV gaps, so the lead stays with SAV_* return values and the language read.

## 19:00 - BootUpFlow runs to the end; reference tools
Traced RVL_BootUpFlow: Init once, then Step 5 times within ~120 ms from SAV_b_InitSystem (8005f234), with bCheckWorstErrors called 3 times, and then nothing. bIsFirstBoot is read later from module code (80a3403c). So the first-boot save flow finishes at once and does not stall on NAND. Refs checked: Eggscantfly/Rabbids-Go-Home-WiiConverted exists but converts the Wii data to the PC port exe (no licence, nothing to reuse); decomp-toolkit exists. Not used: no Ghidra/RenderDoc needed yet. Next: Dolphin FifoPlayer comparison needs a .dff recorded in Dolphin.

## 19:05 - Language is not the difference
Our SYSCONF (system_files.c:172) sets IPL.LNG=1 (English), the same as Dolphin's default for a new Wii, and the game shows its own language screen in autostart anyway. So SYSCONF language is ruled out. Open: Dolphin FifoPlayer .dff comparison and a Dolphin memory reader for the script-object flags.

## 19:30 - Dolphin memory reader works; object counts differ
Wrote a scratch ReadProcessMemory reader for Dolphin (finds the 32 MB MEM1 mapping by the game ID RGWX41 at its start; no Dolphin code or data in the repo). Dolphin -b -e with a separate user dir runs the game; mouse A/shake through the game window gets it through the Nunchuk check (the game asks for a shake), the lab tutorial (needs shake/roll, A alone does not advance) and on to the cart cutscene.
Script objects (vtable 8052dd38) in Dolphin: 25 at the lab tutorial, 335 once the cart cutscene plays (flags 0xf: 296). Ours has about 86 when stuck. So Dolphin creates roughly 250 more script objects after the lab, which is the level's scripts; ours never does. Next: find what creates them in Dolphin (watch the object count while stepping through the lab end) and which guest call sequence is missing in ours.

## 19:50 - Our run with shake gestures
Driving ours with autostart 4 plus shake/roll/A over the pipe from 200 s ends at the name-entry keyboard (the A presses had typed a letter), so the flow differs from Dolphin's (language screen, Nunchuk shake check, lab tutorial that needs shake/roll). Next: script the same step order in ours (language, shake check, lab shake/roll, A) and scan for the 250 extra script objects via a ReadProcessMemory scan of our guest window (base 0x100000000000).

## 20:10 - Live script-object count in ours
Scanned our process guest window (base 0x100000000000) at 120/200/260/320 s: always 12 live script objects (7x0xf, 4x0x3, 1x0x4f), unchanged. Dolphin has 25 at the lab tutorial and 335 in the cart cutscene. The 86 seen earlier were created and freed over time. So ours never builds the lab/level object set at all; the missing step is upstream of the level (the lab/tutorial stage that Dolphin enters after the shake check). Next: capture ours step by step against Dolphin's screens from the language screen on (our autostart 4 skipped the shake check/lab). Tool: rabbids-tmp\oscan.py (scratch).

## 20:30 - Our flow screen by screen
On a fresh profile ours shows the Nunchuk card, then the title asking for A+B together; A alone (autostart 4) never leaves it. Holding A and B over the pipe reaches the file-select screen (3 'Nytt spill' slots, Norwegian text). Dolphin's run differs in that it shows the Nunchuk shake check then the lab. Next: from file select, pick slot 1, enter a name, then follow every screen with shots and the oscan.py object count to see where ours stops building scripts compared with Dolphin (25 objects in the lab).

## 21:00 - Autostart stops at the name screen; OK click not accepted
With autostart 3 on a fresh profile the run gets language, title (A+B), file select and name entry (name 'K'), and then stays on the name screen for the rest of the run, with 12 live script objects (the level set never starts). Moving the pointer onto OK shows the hand highlight, but 'hold a' at 0.7 0.42 / 0.72 0.45 / 0.68 0.40 does not leave the screen. So the user's open 'name-entry click' bug is also what blocks the earlier part of the flow in these runs, and the old 'stuck scene' (Earth/HUD) was reached by another path (a save with a name). Timing of autostart is also flaky: a second run was still on the title at 110 s. Next: check what the game reads for the OK click (KPAD trigger/release edge vs hold; pointer-valid flags) and click OK on the next run with a longer hold and a release after leaving the pointer in place.

## 21:30 - OK press runs no new game code
With WII_RECOMP_FIRST_CALLS=1 the name-entry OK press (pointer 0.7 0.42, press a) produced 0 new first-called functions (2229 before and after), and no IOS traffic beyond the Bluetooth poll. The game ignores the click before reaching any save code, so the cause is in the game's own button test (pointer or trigger edge), not NAND. Next: log KPAD pointer and trigger values the game reads on that screen.

## 22:00 - Driving by fixed sleeps is unreliable
A fully manual drive over the pipe (language press at 60 s, then A+B hold) landed on the Ubisoft logo for ~25 s after the language pick, and the title only appeared at the end, so fixed sleeps miss the screens (the first frame alone takes ~37 s). Also learned: a run started with Start-Process dies when the launching shell command ends, so a whole drive must be one command. Next: make the drive wait on screen changes (poll shots or a log marker) instead of sleeping, and add a faster path through the intro, which also serves the fast-boot item.

## 22:40 - The OK click was only aimed wrong
The pointer y axis runs the other way from what I assumed: a larger y moves the hand DOWN the screen. The OK check icon sits at about pointer 0.7 0.55 (earlier tries at 0.40-0.45 hit the label above it). At 0.55 the click is accepted and the profile menu (SPILL / SLETT) appears. So the 'name-entry click' was a bad aim in my autostart, not a runtime bug (the user's own click bug may still differ). Other buttons: 'b' on the name screen is Back (to file select). Also the press command names are two/one/plus, not 2/1. Next: click SPILL (about pointer 0.38 -0.71) and follow the flow to the lab and level, counting script objects.

## 22:55 - Autostart timing still flaky
A repeat of the OK then SPILL drive (autostart 2, 135 s) found the title screen still up at 60-90 s into the pointer steps, so the OK/SPILL clicks went nowhere; the run varies by tens of seconds between launches. Next: replace the sleeps with a wait-for-screen loop (poll shots for the profile/name screens) so the drive reaches SPILL and the lab reliably, then count script objects.

## 23:10 - Scripted drive reaches the level; object count matches Dolphin
A screen-aware driver (scratch rabbids-tmp\drive.py: classifies each screenshot against a few reference pictures and acts per screen, so launch-time variance no longer matters) now goes language, title (A+B), file select, profile menu (SPILL), Nunchuk shake check, lab, pile line-art, up to the Earth scene with the '0 M' HUD. Two things I had wrong: SPILL is at about pointer 0.37 -0.55 (-0.18 hits SLETT/erase), and after both shake checks the game shows a blue 'Ukjent feil: Fremmedlegeme inne i Wii Remote / Aktiver internkameraet / Trykk pa A' box that needs an A press to go on (nothing else moves it; earlier runs sat here and looked 'stuck' with 12 objects).
Once past it the live script-object count is 332 (296 of class 0xf, 19 of 0x3, 10 of 0xd), against Dolphin's 335 (296 of 0xf) in the cart cutscene. So the level script set IS built; the 'scripts never start' theory is wrong for this path. The remaining difference is the picture: after the pile art ours shows the night Earth with the cart HUD (0 M), camera pointing up, instead of Dolphin's dim alley. Open question: whether that blue error box is a real Wii Remote check failing in ours (IR camera / remote data) that Dolphin passes silently. Next: check what the box tests (IR/pointer validity or accelerometer), and capture Dolphin at the same moment to compare the cart-level camera.

## Script rule scan and Dolphin comparison blocker
The script-object rule scan (rules at object+220, 24 bytes each) gave the same result for our build and Dolphin at the shake check: 5 objects with one waiting rule, the rest without rules. So it does not tell them apart. Dolphin's usage-data dialog blocked the clicks in several 900 s runs, and the config edit did not dismiss it. Level 1 is still not fixed.

## Dolphin drive: dialog gone, mouse-pointer driving too coarse
Dolphin's usage-data dialog is gone now (config was fine; it only needed one run to write the ID). A+B is the right mouse button on top of left, and it passes the title. But the name screen via mouse pointer is unreliable: letters land on the wrong keys and OK stays grey with an empty name, so no run reached the alley in 900 s. Next: give Dolphin a pre-made save (copy a profile into its NAND) or feed it Wii Remote input through its own pipe input instead of the mouse.

## Dolphin reaches the alley with a copied save
Copying our save files into Dolphin's NAND (title 00010004/52475758/data) skips the name screen and file select problems; Dolphin then shows the same blue 'foreign object in the Wii Remote' box (so that box is normal, not our bug), plays the cutscenes and pile art, and lands in the dim alley with the cart and '0 M', waiting for A. At that point Dolphin has 337 script objects (ours 333 at the Earth scene), rule scan is identical again, and the camera slot at 80e5d440 is empty/transient. The module code at 80aeb47c is the same in both. A full RAM diff (first 6.5 MB) is mostly counters. Dumps are in rabbids-tmp (dol.bin, ours.bin), not in git. Next: look for the 4 extra objects and the first Dolphin-only object class.

## SCR_u32_Run does keep running (earlier 'stopped' claim was a counting artefact)
With a traced build (WII_RECOMP_EMIT_TRACE=80115d34,801163e4,80116010 and WII_RECOMP_TRACE_TALLY=1) SCR_u32_Run runs about 3000 times a second in the frozen Earth scene all the way to 420 s, and ApplyProcessRules about 2000 times a second. The old tally only counted the cold tier, which hides functions promoted to the faster tier. So the script engine is alive and the level scripts are running but stay in a waiting state; the question is what each waits for (a signal, a timer, a native's return value, a camera-ready flag). Symbol lookup for the retail ELF is now scratch (rabbids-tmp\sym.py). Next: print the executed script statement or wait-condition of the one camera script object and compare with the stuck state.
