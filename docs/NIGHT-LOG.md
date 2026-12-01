# Night log

What was tried on the level-1 problem, and what came out of it.

## Ruled out / next (summary, keep current)

Ruled out (do not redo): corrupt disc, old save, hang, Bink, float and paired-single translation, Nunchuk and WPAD input, language, SAV save flow, texture decoding, projection/viewport backend (no Y flip, FOV 68.8 degrees, camera pitch 20.8), per-instruction translation (test_recomp_differential.py passes on Windows), group load (FlushWorlds/RegisterWorlds return 1; empty list ptr 0 / count 0 is the normal call shape), upstream fixes (none newer than f4b48b4), script engine stopped (it runs about 3000 times a second), name-entry blocker in Dolphin (copy our save into Dolphin NAND, or use rabbids-tmp drive.py).

Facts: ours has 333 script objects at the Earth scene against Dolphin's 337 in the alley; stuck trigger TrigTest_PivotInBV; pivot OBJ static at about (1046, 1108, -977); module code at 80aeb47c is identical in both.

Ruled out too: the offline pointer-class diff (805aa198 etc. are OSThread structs, an artefact). Next: diff the 4 extra script objects (vtable 8052dd38) by field contents, then what each waiting script object waits for.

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

## The level's scripts DO run: names of the 134 script functions executed
New debug switch WII_RECOMP_TRACE_RUNS=1 (with SCR_u32_Run traced) prints each distinct script function once, with its name (ASCII at +8). In our run to the frozen scene the list includes the whole level set: ESM_Init/ESM_EnterMap/ESM_Loop, AEVT_init, GST_HUD_Init, GST_Objective_Init and GST_Objective_Wait, IA_Bush and IA_Tuto_Lapin_Init, GST_TRG_Init/Idle, SCamAdjust_*, SCamera_Init and SCamera_Main, PJ_Rabbidz states (Move, Formation, KDI), PJ_BUGROB states (Move, DashOmni), GFX_Init/GFX_WaitDeath, InGame_MagmaMenu_Track_Reflex. So the level logic and its player and camera scripts start; the 'scripts never take over' theory is wrong. The CAM_ViewMatrixSet_C call per frame is probably SCamera_Main handing over an object whose matrix is still identity. Heap addresses differ between Dolphin and ours, so raw address compares (80e5d440) are meaningless. Next: find the OBJ that SCamera_Main follows and why its matrix is never set (PJ_Rabbidz/cart placement, or a native that sets object matrices).

## Script run counts (WII_RECOMP_TRACE_RUNS now also prints counts every 20 s)
In the frozen scene SCamera_Main runs 672 times, GST_Objective_Wait 670, ESM_Loop 3359: the camera and objective scripts loop every frame, they are not waiting on a missing start. So the camera script runs but its output (CAM_ViewMatrixSet_C, identity matrix) is wrong or ignored. Next: disassemble what SCamera_Main (function object at its first run, bytecode behind it) reads, i.e. which object/matrix natives (OBJ_*Matrix*, PJ_Rabbidz position) it samples, and check those return real values.

## The module's script-hash switch never misses
WII_RECOMP_TRACE_RUNS=1 with EMIT_TRACE including c00fedbc prints every distinct script hash the module switch resolves (320 in a 300 s run, all from the caller at 8011105c). I also hooked the switch's default exit (returns 0 = unknown hash): zero misses, so no script function the game asks for is missing from our translation. The fault is therefore in values the scripts read/compute (matrix/object natives, arguments), not in missing script code. Next: trace the natives the camera script (offset 27b214) calls before CAM_ViewMatrixSet_C and the OBJ matrix sources feeding SCamera_Main. Note: a rebuild of the title needs make_disc.replace_native to repack the .wrd; ninja in recomp/build-RGWX41 only makes title.dll.

## Nobody writes the camera object's matrix
CAM_ViewMatrixSet_C(0, obj) takes an OBJ, not a matrix (import mapping from m0_table.c sites; OBJ at 80e5d440 this run, 80e0fdc0 another: heap-dependent but stable within a run). New switch WII_RECOMP_TRACE_CAMOBJ=1 (with EMIT_TRACE of 801213d0 plus the OBJ setters 80162744 PosSet, 80162658, 801623f0, 801631bc/8016337c/8016353c Horizon/Sight/BankingSet, 80165754 OrientTo, 80165ad0, 8016372c HieSetFather, 80162840, 801616ac, 80161ab0, 80164534, 801648ac, 80164d74, 801659b4, 801637d8) prints each native that gets that OBJ in r3/r4/r5: none in 200 s. Meanwhile PosSet runs 138k, SightSet 138k, BankingSet 64k times, so objects are being moved, just never the camera object. So the camera OBJ is never positioned/oriented by any script native: either the script that should (CCAM_* / SCamera_Main) writes the object fields directly in module code, or the camera is meant to be parented (HieSetFather ran only 31 times) to the cart/player. Next: find OBJs that receive HieSetFather and SightSet from SCamera_Main/CCAM scripts (use lr), and compare with Dolphin by scanning for the camera OBJ via CAM_ViewMatrixSet's argument in Dolphin (read r4 via the same script object layout).

## Camera object layout, and a rotation-matrix scan of both RAM dumps
With WII_RECOMP_TRACE_CAMOBJ=1 the camera OBJ is a record whose +0 points to a 4x4 float block: rotation rows in words 0-2, 4-6, 8-10 (a unit-length, near-identity rotation, yaw/pitch about 0.005/0.05) and the position in words 12-14 = (0, -0, 1); words 3, 7, 11, 15 are padding (word 11 holds a heap pointer, harmless). It never changes in 250 s. A scan of the full RAM dumps for orthonormal 3x3 blocks (t14.py/t15.py in the scratch folder) finds 62 distinct translations in ours vs 50 in Dolphin at the alley, but the Dolphin-only ones with magnitude ~1000 sit in the 805xxxxx-807xxxxx data area (stale maths scratch), so they are not level object positions and prove nothing. Dead end for dump-diffing; the next useful test is dynamic: log the camera OBJ's +0 matrix pointer owner (who allocates the block at CCAM/SCamera init) and who should write it, or capture Dolphin's CAM_ViewMatrixSet_C argument with a breakpoint at 801213d0 (Dolphin debugger) to read its matrix at the alley.

## Wake-up 01:40: game clock and heap objects
Dolphin has about 496 object-layout matrices against 14 in ours, but the heap names differ by only about 100 strings (mostly PNJ_Fuyard, PNJ_Roamer): the extra Dolphin memory is the moving crowd, not a missing level. The game clock (TIME globals at r13-26348) advances normally (0 -> 84.8 -> 108.0 s, dt about 0.007, factor 1.0), so timers are not the blocker. The camera object is still never written.

## Wake-up 01:33: only four CAM natives run
Tally over 240 s of all 16 CAM_*_C natives: only ViewMatrixSet (6400), ViewFocalSet (6400), ViewPosGet (7200) and View2Dto3D (5000) are ever called. No script sets camera position or orientation directly, so the camera pose must come from the camera OBJ being moved by the object system (hierarchy/father or an update step), which never happens in ours.

## Wake-up 01:41: no hierarchy link for the camera
OBJ_HieSetFather_C ran only 3 times in 200 s (children 80e5d614, 80dc0f80, 80dc0968, none the camera OBJ 80dc0aa0 / 80e5d440), so the camera is never parented to the cart or anything else. The camera OBJ is also replaced once (80dc0aa0 then 80e5d440, set from different callers), so the second one is the level camera, created by module code and never moved. Next: find what moves a camera OBJ in Dolphin (hierarchy or a per-frame update call) and which step is skipped in ours.

## Wake-up 01:49: camera pose has no alias writers either
Widened the camera-object trace to match the OBJ pointer and the three pointers stored at its +0/+4/+8/+12 as first argument of OBJ_PosSet/SightSet/BankingSet: still zero hits in 200 s. The camera-set script function (module f_c027b214) only fetches an OBJ through import 601 (a module-internal call, not in m0_sites), then calls ViewMatrixSet and ViewFocalSet(const). So the pose is whatever the engine keeps in that OBJ; it is not written by any traced native, hierarchy call or alias. Remaining suspects: the OBJ update done by compiled engine code outside the traced natives (an update-all-objects pass that is skipped), or the OBJ being a different object than the one the cart moves. Next: identify import 601 and the per-frame object update path.

## Wake-up 01:56: the camera OBJ is the script's own object
Import indexes in module code are site index + 5 (ViewMatrixSet is site 809 / import 814). Import 601 is site 596 = SCR_ObjMe_C, so SCamera's camera OBJ is the object the camera script itself is attached to. Its pose therefore has to be driven by modifiers (MDF) attached to that object or by other scripts calling OBJ_PosSet on it; nothing else wrote it (previous entries). Next: list the camera OBJ's modifiers (OBJ_MdfCountGet / OBJ_MdfByRankGet / MDF_GetType are in the site table) and compare their count and types with Dolphin's copy of the same object.

## Wake-up 02:00: modifiers are busy
Tally of the MDF natives over 200 s: OBJ_MDFGet 293k calls, MDF_Setf 17k, MDF_ControlApplySet 11k, MDF_ControlRenderSet 11k, MDF_Seti 5.5k, MDF_Setv 207, OBJ_MdfByRankGet 5; MDF_GetType/IsApply/Reinit/OwnerGet are never called. So scripts keep driving modifiers (control apply/render toggles, float settings) as in a live level; the missing piece is not 'no modifier activity'. Next: log MDF_Setf/Setv arguments (modifier id, key, value) per object to see which ones drive the camera and what value they set, and compare with Dolphin by dumping the same OBJ's modifier list.

## Wake-up 02:08: MDF_Setf callers
Only 7 distinct (caller, key, index) combinations of MDF_Setf in 200 s: five on one modifier 900a58d4 (keys 3 and 6, values 0/1, from module callers 8091c460-8091d850) and one on 90b54f98 (key 0, index 7, value -3, caller 80b8ce00). So the 17k calls are a few modifiers toggled repeatedly, not a camera/follow setup. Nothing sets a camera pose by modifier either. The camera object seems to stay at its initial state because whatever should place it (a level-start event in the script chain) never fires. Next: look for the script that runs once at level start in Dolphin's order (GST_HUD_Init, PJ_Rabbidz init) and check which of the module's init-time script functions never ran in ours versus Dolphin.

## Wake-up 02:15: 15-minute run
Ran the clean build for 900 s with the scripted driver (A pressed and nunchuk shaken every few seconds in the level). It stayed in the night-sky scene the whole time; screenshots at 334 s and 898 s differ by only 737 pixels (of about 920k). So this is not a slow cutscene that needs more time: the sequence never advances. Next: use the previously found script list to check which script waits on something (GST_Objective_Wait loops 670 times) and read its condition from the translated module code.

## Wake-up 02:33: no EVE (event track) native is ever called
Tallied all EVE_* natives (PlayAll, StopAll, ReinitAll, PlayTrack, StopTrack, ReinitTrack, IsTrackRunning) and TRG_* natives over 200 s of the stuck level: zero calls. Event tracks drive cutscene-like sequences (camera moves, spawns, HUD prompts), so a level whose scripts never start a track would sit exactly in the 'nothing happens, scripts loop' state we see. Next: find which script normally calls EVE_PlayAll/PlayTrack at level start (search the module code for imports of these natives via the site table, then find their callers' hashes) and why that script does not reach the call (likely a condition in GST_Objective_Wait or ESM_Loop).

## Wake-up 02:40: the script functions that start event tracks never run
In the translated module only four script functions import the EVE natives: f_c010861c (EVE_PlayAll), f_c0108b00 (EVE_PlayTrack), f_c010e1e4 and f_c010e350 (EVE_IsTrackRunning). Traced all four for 200 s: none ever runs, so no level script starts or polls an event track. They are reached only through the module's function table (no direct callers), i.e. as script commands invoked by name. Next: find which script commands/hashes map to them (their position in m0_functions and the hash switch cases) and the level script that should invoke them (likely a map-start script that ESM_/GST_ scripts wait on).

## Wake-up 02:47: the module's symbol names are in RAM
The module's mangled C++ names sit in one string table in guest RAM (about 80c10984-80cd77d4, 20,109 names, same in Dolphin and ours), e.g. SCamera_libs (Kamera_Blend, Camera_Bunnies_Set, CamBunniesDistanceSet ...), CUSTO_Camera / CCAM_TRACK_Init, _Reflex, _End and CCAM_STATE_LOOP (a custom state-machine camera class), PNJ_*_libs. The table is in address order but does not line up one-to-one with the 19,915 entries in m0_functions (the camera-set function at ordinal 16320 matches roughly name index ordinal-570, i.e. the SCamera_libs block near name 15749), so function names can be recovered approximately; EVE calls are only in four functions and none runs. The camera that matters is probably CUSTO_Camera: its TRACK/STATE_LOOP methods never show up as running script functions. Next: trace the CUSTO_Camera methods by offset (nearest names to the SCamera_libs block) and see whether CCAM_STATE_LOOP/CCAM_TRACK_Reflex ever run.

## 02:58 Trace hooks for module functions are unreliable
The profile counts f_c010e350 (EVE_IsTrackRunning script) at 494,840 runs, but a trace build hooking even the known-running camera function c027b214 printed no tally lines. Earlier 'never runs' results for module EVE functions are therefore not trustworthy; use profile.txt counts instead.

## 03:03 Profile check
Profile holds 1,244 module functions; the hottest (+3213c0, +2ba7c, +328030, +246fcc) run millions of times, so the script engine is busy. Next: map +10e350 callers and the CUSTO_Camera state loop by ordinal, then compare with Dolphin at the end of the pile art.

## 03:20 Module hooks do work; a script polls an event track forever
The earlier empty tallies were just runs shorter than the time to reach the level. A 330 s run shows c027b214 (camera script) runs exactly once, while c010e350 (EVE_IsTrackRunning wrapper) is called about 370 times a second without end. So a script is waiting for an event track that never finishes, and nothing else moves the camera. Next: find who calls c010e350 and which track id it asks about, and why that track never ends (its timeline needs a clock, a movie or a trigger).

## 03:35 Who polls
Per-call trace: c010e350 is polled by exactly five script objects (r3 8138244c, 813b3ba4, 813b51c8, 813b67ec, 813bd888), always from lr 80115ebc, r4=1, about 800 calls each in the first 4000 - all five wait on an event track and none ever sees it end. c027b214 (camera) runs once from the same caller. Next: read each object's track id/timeline struct (+0..+0x40 of those r3 values) and see what clock or trigger advances it. dist is rebuilt clean.

## 03:45 c010e350 is not an event-track check
Dumping the five polled objects (new evepoll print in debug.c): the first holds the ASCII string 'TrigTest_PivotInBV', two others hold small ids (4, 5), two hold 3x4 transform matrices (identity; a small rotation). So c010e350 is a trigger test (is a pivot inside a bounding volume), and the module name-table offset drift made it look like EVE_IsTrackRunning. The level scripts wait for a pivot (cart / player) to enter a trigger volume that never happens, which fits the cart never being placed or moved. Next: find the pivot object tested (field +0x24/+0x28 chain) and its position vs the BV, and who should move it (physics/cart spawn).

## 03:55 Trigger test contexts
f_c010e350 is a script state function: with ctx(+16)+5624 = -1 and ctx+1128 != 0 it calls f_c010d3e8(ctx+1132, ctx+1360, ctx+1356) (a volume test) every call and returns 2 (keep waiting) until it passes, then runs follow-up natives and returns 3. Four of the five contexts sit in this state (5624=-1, 1128=1); the first has a countdown (5624=1) that adds 10000 then fires import 285. Next: dump ctx+1132 (volume) and ctx+1360 (point) for the four and compare with the cart/player position.

## 04:05 Trigger descriptor
ctx+1132 is not a bounding volume but a trigger descriptor: flag 1, type word 0800c2e8, name 'TrigTest_PivotInBV', and only two pointers (+1212 = 80a92ec8, +1260 = 80dc16d0; the latter is near the camera object 80dc0aa0/80e5d440 range), rest zero. So the test compares a pivot of that object against a volume the descriptor names; f_c010d3e8 always answers no. Next: trace f_c010d3e8 (args, result) and read what 80a92ec8 / 80dc16d0 are.

## 04:20 The wait is on SCR triggers
f_c010d3e8 (called by the polled state function) uses imports 487 = SCR_IsValidTrigger_C and 488 = SCR_CallTrigger_C on the descriptor at ctx+1132: the script waits until its trigger is valid and has been called. Trace of SCR::ResolveTrigger/LoadTrigger/ResetTrigger (80105824/80105780/80105744): each ran 8-11 times at load, so triggers do resolve. SCR::CallTrigger (80117070) ran 3865 times in the first 4000 traced calls, all from 800c183c (the engine's own per-tick pass). Next: read the trigger struct (signal pointer, stock) for the TrigTest_PivotInBV trigger and see whether IsValid (80130d... 801310d8) says no, or the signal never fires (CallEGLTrigger 80116f6c never appeared).

## 04:35 Trigger natives
Tally over 300 s: SCR_IsValidTrigger_C 42k, SCR_CallTrigger_C 22k, SCR::CallTrigger 9k; CallEGLTrigger and SCR_TriggerSetSignal never run. IsValidTrigger_C is just 'trigger+80 != 0' (true for our descriptor: 80a92ec8). CallTrigger_C forwards (trigger+84, 0) to f_80117168, which runs the handler at trigger+76/80 through f_8010f044 under a global lock (f_801c8220). So the trigger is valid and gets called thousands of times; the wait state needs the call to report a result (our descriptor's +84 slot is 0). Next: dump f_80117168's return and f_8010f044's args, and compare with Dolphin's value for the same trigger (heap address will differ; find by name string TrigTest_PivotInBV).

## 04:55 Trigger handlers
f_80117168(trigger, arg) runs a handler stored at trigger+80 (owner at +76, arg slot +84). New trigcall print in debug.c shows the handlers are module functions (80a435c0, 80a31f34, 809e422c, 80a9330c...) called from CallEGLTrigger-adjacent code (lr 80116eb0/80116f38) and from module callers (80971e18, 80a452e0, 80983b80). The TrigTest_PivotInBV trigger's handler is 80a92ec8 (the neighbours 80a92d2c, 80a9330c, 80a9338c are in the same module block). Next: hook the module functions behind 80a92ec8 to see what it returns (module offset = 80a92ec8 - m0_code base), as that return value is what the waiting script gets.

## 05:15 The TrigTest trigger never reaches CallTrigger
Watching f_80117168 for a trigger whose handler (+80) is 80a92ec8, the value dumped at ctx+1212 of the polled TrigTest_PivotInBV context, printed nothing in 300 s. So the descriptor that the poll function tests is not (or no longer) reaching CallTrigger with that handler: either the handler slot is rewritten after the first poll, or f_c010d3e8 exits early (its import 487 IsValid false at the first step, or the mode word at ctx+1356 sends it to the c010d490 branch). Next: print ctx+1132 +76/+80/+84 and ctx+1356 on every 500th poll to see them change, and the return of f_c010d3e8.

## 05:00 Correction and poll state
Correction to 05:15 entry: that run copied only the exe, not the .wrd, so the trace hook was missing and 'never reaches CallTrigger' is NOT established. Always copy games\RGWX41.wrd to dist with the exe for trace builds (the hooks live in the .wrd's native code). Verified with a proper build: the four stuck contexts hold f1128=1, mode word (ctx+1356)=0, descriptor +76=0 (no owner), +80=80a92ec8, +84=0. With mode 0, f_c010d3e8 returns 1 as soon as IsValid and CallTrigger both say yes, so the script is waiting on SCR_CallTrigger_C returning nonzero from handler 80a92ec8 (shared by many triggers, called from module code at 80941d30). A direct filter on the first stuck trigger (813b3fc0) printed no calls in 330 s, so either the heap address moved or the call never happens. Next: key the filter on the descriptor found via the polled ctx at run time (not a fixed address) and print the handler's return.

## 05:40 The TrigTest handler is f_c022e468
Keyed at run time (stuck_trig in debug.c), the stuck trigger is called about 1200 times in 330 s from module code (lr 80971e9c, m0_code + 0x10d440 so m0_code = 0x80864a5c), handler 80a92ec8 = module offset 0x22e468 = f_c022e468. That handler calls SCR_ObjMe (import 601), SCR_MdfMe (663), SCR_ObjMe again, and then f_c022c810, which the profile ranks among the hottest module functions (2.97M runs). So f_c022c810 is the pivot-in-bounding-volume test body. Next: hook c022c810 and c022e468, print its inputs (pivot pos, BV) and the returned r3 for the stuck trigger, and compare with the cart position.

## The pivot test uses ZDE volumes (06:10)

 The stuck trigger handler f_c022e468 calls f_c022c810, which loops over up to 5 type-19 children of an object (OBJ_MDFGet_C), checks MDF_IsApply_C, then ZDE_ZdePosOverlap_C against the position from OBJ_PosGet_C. In 330 s: OBJ_PosGet 320k, MDF_IsApply 19.5k, ZdePosOverlap 19.5k (equal, so every applied volume gets an overlap test). Next: print the overlap result and the position/volume to see if the pivot is simply outside the volume.

## The pivot sits far from the volumes (05:30)

 ZdePosOverlap is called from module code 80a912f4 with pos (1046.1, 1108.6, -977.2) against ZDEs whose local centres are small (e.g. -26.8,-15.1,-0.9 / -2.6,-8.2,-11.9 / 8,-1,-1). The z of the pivot drifts by only ~0.1 over 2000 calls, so the pivot is not moving: whatever carries it (the cart/player falling in) is not being driven. Next: find who writes the pivot position (OBJ_PosGet source object) and whether the ZDEs carry a world matrix; compare with Dolphin.

## Pivot object not found by call order (05:55)

 Pairing the last OBJ_PosGet_C call with the next ZdePosOverlap_C call does not work: the PosGet destination (806d6a68) is 12 bytes before the zde point (806d6a74), so the pivot position is read by a separate call (PosGet 320k vs zde 19k). Next: hook the module function f_c022c810 itself and print *r5 (the pivot OBJ) and its position fields, rather than guessing from natives.

## Pivot function arguments (06:20)

 f_c022c810 is called with *r5 = 80dc16d0 (the pivot object, same every time) and *r6 = a different volume owner each call (80f18320, 80f175b8, ...), flags 0 0. The pivot object's word at +0x18 reads as a float that keeps changing (12.0, 192.1, 3.0 between samples), so it is a live value, not a static placement; OBJ_PosGet reads the position through a pointer, not from these words. Next: follow the pointer inside 80dc16d0 that OBJ_PosGet_C dereferences (disassemble 80161bb4) and print that matrix.

## The pivot never moves and is never PosSet (06:40)

 OBJ_PosGet_C reads x,y,z from *(obj)+128..136 (recomputing through f_8015858c when obj+24 bit 0x8000000 is set). The pivot OBJ 80dc16d0 reads (1046.12, 1108.59, -977.2) every call and flag24 stays 40401c01 (clean). Hooks on OBJ_PosSet_C and OBJ_PosSetCut_C never fire for it in 330 s. So the pivot (probably the cart/player) is parked at a far world position and nothing moves it into the trigger volumes. Next: find what should place/move it (physics or a cart-start script) by tallying OBJ_MatrixSet / MDF / physics natives on this obj; compare with Dolphin where the same obj moves.

## No position native touches the pivot (06:50)

 Hooked OBJ_PosSet_C, PosSetCut_C, LocalPosSet_C, local_PosSet_C, RestoreInitPos_C and RotationSetM44_C: none is ever called on the pivot object 80dc16d0 in 330 s. If it should move, module code writes its position block directly (or it is meant to be set by a level-start script that never runs). Next: scan the 134 running scripts for ones that should own this object (cart start), or add a store watch on 80df24a4+128 to name the writer in Dolphin vs ours.

## Phase 1 data dump in the stuck 0 M scene (07:20)

 Frame dump (9406 draws): 9395 use projection regs 0.8222 0 -1.4617 0 -0.0000 -0.0500 kind 0 (perspective; y scale negative, vertical FOV 2*atan(1/1.4617)=68.8 deg, so the '69 degrees' may be the FOV, not a pitch); viewport regs 320 -228 2^24 662 570 2^24 (GXSetViewport 0 0 640 456 near 0 far 1; height negative as on hardware); 2D uses ortho kind 1. Camera OBJ rotation (CAM_ViewMatrixSet_C) = Rx of 20.8 deg (components 0.3548/0.9355), yaw 0.3 deg; 69.2 deg is acos(0.3548). Draw 129: position matrix translation (841.8, 583.8, -1309.3), vertex colours 0.12-0.27, material 232637ff, so terrain inputs are dim, not zero. Backend: gx_transform.c read_projection (145-161) uses GX formulas as is, gx_draw.c apply_viewport (320-325) negates the viewport y scale (half_height), Vulkan negative viewport height: no extra flip found. State: WOR_IsLoading_C polled ~200/s, MSSG_Push/SetNull 5.6k, CAM view natives every frame, WPADRead 19k calls, pivot still unmoved.

## Forced ZDE_ZdePosOverlap_C = 1 test (07:40)

 Patched f_80155514 to return 1, repacked the title, ran 300 s: still the same night Earth scene with 0 M, no Hold A. So the pivot-in-volume test is not the only gate; the scene itself (camera, terrain, start trigger) is wrong before that. Patch reverted, clean build restored.

## World load calls in ours (07:55)

 Hooked WOR_LoadGroup_C/LoadList_C/LoadGroupMask_C/FlushList_C (debug.c, worload lines). In the first 120 s: LoadGroup(2510148f,0,25100dd4,80cdf8f4) from 809e6bd0, LoadGroup(25100920,1,25100dd4,0) from 809e6d9c, LoadGroupMask(60001c2c,1,25100dd4,80ce0a7c) from 809e6d88, FlushList twice from 809e6e54. All callers are in module code 809e6xxx (a level-start script). Group ids 2510148f / 25100920 / 60001c2c are the level worlds being asked for, so the request does happen. Next: in Dolphin read the world list (806db15c family) after the band cutscene and compare which group ids are present; check whether ours resolves 25100920 to a real world (file lookup in RGH.BF) or silently finds nothing.

## ViD load path in ours (08:10)

 Hooked the ViD load steps (vidload lines). Each WOR_Load* call runs b_LoadGeneric (8009d90c) -> LoadList_Init -> b_LoadList_FlushWorlds -> RegisterWorlds -> LoadList_Do -> LoadList_End, and completes. But the register/flush calls for group 2510148f and 25100920 get world list pointer 0 and count 0 (args r5=r6=0), while the mask load 60001c2c gets list 80deab84 with count 0xc8 (200). So the two group ids resolve to an empty world list in ours. Next: read the same ViD object (806d9144 +8216.. world list fields) in Dolphin right after the band cutscene and see if the group loads there carry non-empty lists; if so, the table that WOR_LoadGroup_C fills r8/r9 from (args 25100dd4/80cdf8f4) is filled wrongly in ours.

## Correction and disc reads (08:30)

 The empty world lists are normal: WOR_LoadGroup_C (f_8016ad28) always passes list 0 and count 0 to ViD::b_LoadGroup (r6=r8=r9=0), because the group id is resolved inside the loader; only the Mask variant passes a list. So that lead is closed. WII_RECOMP_DISC_LOG=1 over 150 s: 1022 reads; once the stuck scene is reached two 64 KB-chunk streams keep advancing steadily (offsets ee3236c0.. and ee4be3c8..), most likely music/ambience streams, so the disc is serving data and no read is failing. Not yet mapped to files (needs the FST). Next: map the offsets to disc files and check which BF holds the level world for group 25100920, and whether LoadList_Do reads it at all.

## The level worlds do load (08:45)

 Interleaving WII_RECOMP_DISC_LOG reads with the load calls: LoadGroup 2510148f finishes synchronously after about 50 disc reads, LoadGroup 25100920 (async, thread) reads about 113 chunks before its FlushList, and LoadGroupMask 60001c2c reads about 118 chunks. So the group loads do pull data off the disc and complete; 'no level load' is not the difference. The level is loaded but its objects are not placed or its picture is wrong (pivot static, ~86 script objects against Dolphin's 335). Next: compare what the loaded groups contain (object/script creation after LoadList_End) with Dolphin's 335 script objects.

## Script object creation (SCR_New/SCR_TaskAdd_C)
Our run makes 200-249 calls to SCR_New/TaskAdd_C within 200 s, from about 70 distinct module callers, so the level scripts do spawn objects. The Dolphin count of ~335 is a vtable scan, not comparable call-for-call. Next: compare per-caller counts with Dolphin at the same moment.

## Vtable histogram attempt
Added a vtable histogram tool for ours and Dolphin. Ours has 100 vtable kinds at the stuck scene. The Dolphin run stayed at 12 script objects for 10 minutes (the scripted inputs did not get it past an early screen), so no like-for-like Dolphin histogram yet. Next: drive Dolphin past the early screen by hand, then diff.

## Dolphin stuck on name entry (08:55)
Two more scripted Dolphin runs stayed at 12 script objects: Dolphin sits on the Swedish name-entry keyboard (OK at the bottom right) and the click script does not get through it. The earlier 335-object reading came from a run that got past it. A hand-driven Dolphin run (or a save with a name already entered in dolphin-user) is needed for the vtable diff.

## Dolphin scripted run, 25 minutes (09:50)
The OK click does pass the name entry (screenshot shows the three 'Nytt spel' slots), but the scripted run then stays at 12 script objects for the full 25 minutes, so the slot select and the later menus need different clicks. Scripted Dolphin driving is not worth more time; the vtable diff needs a hand-driven Dolphin or a save made once by hand in dolphin-user.

## Status check (10:00)
Audio dry-outs are already explained: they happen when the game itself stalls about 0.5 s loading the cart cutscene, longer than the ring's 200 ms ceiling, so they follow the load speed, not the audio code. The store_watch hook in debug.c is declared but no generated store calls it, so no writer of the pivot position has been seen; a page-protect watch (memory_watch.h) on the pivot's page is the next way to catch one. Dolphin comparison still needs a hand-driven run.

## Camera event and OrientTo never run (10:05)
Traced CameraEvent_Play, CameraInterpEvent_Play, GetEventObjMatrix_camera, b_GetNextEventPos/Rot_camera, CAM_OrientTo and CAM_OrientToAimSet for 250 s in the stuck scene: none is called even once (tally prints only on a traced call). So no camera event track or orient-to order is active, and the camera is only ever set by CAM_ViewMatrixSet_C from the camera script object. Next: find what in Dolphin starts a camera event or OrientTo at the cart start (needs a Dolphin breakpoint run).

## Dolphin name entry, third look (10:30)
Watched the scripted Dolphin run: the generic clicks of the driver type letters into the name field ('MM', 'LM') and the OK click often misses (the game's pointer sits at the far right of the screen, so the host mouse to Wii pointer mapping is off for this window). ddrive.py clicks were reduced to OK plus the middle slot after 90 s, which did not get past name entry either. Scripted Dolphin driving is abandoned for good; the comparison needs a person at Dolphin.

## Input latency audit (10:40)
Present path: FIFO by default (vsync on), MAILBOX and IMMEDIATE reachable through the launcher's Vertical sync list or WII_RECOMP_PRESENT, WANTED_SWAP_IMAGES and FRAMES_IN_FLIGHT bound the queue in gx_vulkan_device.c. Nothing obviously wrong; the only cheap latency lever is vsync = mailbox. Not made the default because frame pacing at 60 fps has not been measured with it. A real measurement needs a camera or a click-to-photon test.

## Boot time check (10:57)
A muted launch of dist\RabbitsGone with the clean build had logged 'sound: second 73' at frame 3600, so at 60 fps the game's first frame comes after at most about 13 s, not the 37 s noted earlier (that figure was from an older build). Fast boot is therefore not the bottleneck; per-second audio logs show the ring empty (0 held, ~32000 dropped a second) only because the run was muted.

## Targeted protocol reply (17:40)

 Re-sent protocol answered from existing dumps (no new run): A = no backend flip (gx_transform.c read_projection 145-161, gx_draw.c apply_viewport 320-325; 68.8 deg is the FOV, camera OBJ pitch 20.8 deg); A2 terrain inputs dim, not zero (vertex colours 0.12-0.27, material 232637ff); B = group loads 2510148f/25100920 get world list ptr 0 count 0 in ViD (b_LoadGeneric 8009d90c -> RegisterWorlds), pivot trigger unmoved. Next single test: find what fills r8/r9 (25100dd4/80cdf8f4) for WOR_LoadGroup_C.

## Group load check (flushW/regW)
Instrumented b_LoadGeneric: for group 2510148f, FlushWorlds returned 1 and RegisterWorlds returned 1. The empty world list (ptr 0, count 0) is the normal call shape for a group load, so the earlier verdict B was wrong. Worlds do register; the blocker lies elsewhere (what starts the cart/camera script). Dist restored to the clean build.

## Differential approach start (17:50)
Upstream Zontex/wii-recomp has no commits beyond our base (f4b48b4): no upstream fix to pull. Repo's test_recomp_differential.py (translated vs interpreter per instruction) does not compile on Windows clang (test harness build error), so the CPU-family differential has not run. A Dolphin trace comparison still needs a hand-driven Dolphin run past the name-entry keyboard (scripted input cannot).

## CPU differential on Windows (17:58)
test_recomp_differential.py now builds and runs on Windows clang (win_compat.c plus the forced win_compat.h include; harness field renamed so the Windows cpu macro does not clash). Result: OK, translated code and interpreter agree on every instruction family tried. Per-instruction translation errors are unlikely to be the level-1 cause; next lead is Dolphin vs ours from boot to the pile art.

## Offline class diff dol.bin vs ours.bin (17:58)
Pointer-histogram diff of the two 24 MB dumps (class-like pointers 0x805xxxxx): Dolphin-only targets 805aa198 (34), 805a6db0 (9), 805aace0 (3), 805a6750 (1); ours-heavier 805b3420 (31 vs 16), 805faa20 (18 vs 10). The heuristic is crude (the first word of 805aa198 points at Render__3ViD, 805a6db0 at CleanupThread; likely not all true vtables), so no verdict. Next: identify what writes 805aa198 (a render-list node or a world object) in the translated code, and whether ours ever creates it.

## The Dolphin-only classes are an artefact (17:58)
805aa198 is the main OSThread (set up in f_8036e910, __OSThreadInit area; 800000e4 current thread equals 805aa198 in BOTH dumps), and 805a6db0 is another thread struct. The histogram heuristic only counted a pointer when the pointed-to words looked like code pointers, which depends on saved register contents in the thread context, so the earlier 'Dolphin-only classes' are not missing objects. Ruled out: the offline pointer-class diff. Next: scan both dumps for the script-object list (vtable 8052dd38) and diff the 4 extra objects by their field contents, not by pointer heuristics.

## Script objects by field (18:05)
Scanning both dumps for vtable 8052dd38: Dolphin 337, ours 333. Per class (word1) all counts equal (15:300 vs 296, 3:19, 13:10, 79:5, 12:2, 1376256:1) except class 15, which has 4 more in Dolphin. Their word2/4/5 are 0 like most others; heap pointers and a running counter in word3 differ in every object, so a field diff is noise. Nothing identifies the 4 objects. Next: name them via the owning script (what each class-15 object's word6 points to is its script data; map word6 addresses to the BF-loaded script ids), or find which level-start native creates class-15 objects and whether ours calls it.

## Class-15 signature diff (18:08)
Signature of the data behind word6 of each class-15 object (heap pointers masked): the two dumps share almost no signatures (the target holds floats and counters), so it cannot name the 4 extra objects. Dead end; no more memory-pattern diffs of these dumps. Next must use a symbolic route: trace creation of class-15 objects (find the constructor that writes vtable 8052dd38 + class 15, hook it with EMIT_TRACE and log caller LR) in ours and in Dolphin (breakpoint), and compare the creation sequence.

## 18:35 scrnew creator counts
Traced build (SCR_New hook) ran: keys are address^lr, ~200+ creations by ~70 distinct AI2CPP callers (e.g. 00b7e334=20, 00bf84d0=19, 00868674=19). No Dolphin per-caller numbers to diff; not a usable lead without a Dolphin-side count. Note: a copied exe+wrd needs the 5 DLLs beside it or it exits silently (that hung drive_tr for 25 min). Clean build restored to dist.

## 18:45 Pivot is at the same place in Dolphin
Float scan of dol.bin (Dolphin, alley) vs ours.bin: both contain (1046.1, 1108.6, -977) triples at the same addresses (806d55b4.., 806d581c, 806d5870, 806d594c). So the pivot being parked at that position is NORMAL; in Dolphin it sits inside the alley's trigger volumes, in ours the ZDEs it is tested against belong to the wrong (Earth) world. This overturns the 'pivot never moves' lead: the fault is which world/ZDEs are active, not the pivot. Next: find the world-activate/switch call (WOR_*_C that selects the active world after LoadGroup) and compare which world id Dolphin selects.

## 18:50 Re-read of lines 66-163: where the world could be switched
Ours makes exactly 3 group loads (2510148f, 25100920, 60001c2c) and one FlushList, all from module 809e6xxx before the pile art; no WOR_Load*/CAM_*/MGM_* native runs afterwards. If Dolphin issues a further load/flush after the pile art (alley world), ours never reaches the script that asks for it. Untested: Dolphin-side count of calls to 8016ad28/8016af4c/8016ae2c (log-breakpoints with the Dolphin debugger). Next: set log-breakpoints on those three plus WOR_FlushList in Dolphin and play to the alley; if extra calls appear, the caller address names the script that ours never runs.

## ZdePivotCollide results (sampled 1/3000)
Sampled 72 results: 7 ZDEs (905e8e48 905e964c 905e9c9c 905ec370 905edb18 911a5154 911a6cc8) always return 0; 905e86f4 returned 1 once. Next: compare these ZDEs' type/size/owner matrix with Dolphin to see whether the pivot is truly outside.

## Pivot volume test works (instrumented, 400 s run)
ZDE 905df8d4 (sphere, radius 20, centre 0.7/4.0/0.03 from the pivot) returns 1, so ZdePivotCollide itself is correct and the pivot IS inside a volume. The other 7 sampled ZDEs are 24-1000 units away and correctly return 0. Ruled out: float/paired-single path of the volume test. Next: what the script does after the test returns 1 (the caller of ZDE_ZdePosOverlap and the event it should raise).

## Who hits the pivot volume
In a 400 s run b_ZdePivotCollide returned 1 only once: zde 905e86f4, caller LR 800c192c = SNK::GetGoPlay (800c1780, 588 bytes). So the pivot-in-volume test is reached from the SNK (rail/cart) code, not from a level script trigger. Next: disassemble/trace SNK::GetGoPlay, find what it checks beyond the volume hit (go flag, state) and compare its object fields with Dolphin.

## SNK::GetGoPlay decoded (800c1780, part0017.c)
It is a generic script-condition evaluator: switch on byte at cond+0 (cond = this+44): 1 = pivot-in-ZDE (ZDE chosen through f_8015ccc4 list lookup, then b_ZdePivotCollide), 2 = f_801310d8/f_80117070 object test, 3 = halfword at +116, 4 = always true, 5/6 = field +84 nonzero, 7 = flag at [r13-25228]+2600. Bits 8-15 of cond+0 = negate flag (cntlzw trick). So the pivot volume is only one condition kind; the stuck 'go' state may be a different kind (2/3/5/6/7). Next: log type, result and condition address per GetGoPlay call over a 400 s run to see which kinds stay false.

## GetGoPlay stats over 400 s (140k calls)
Kind 1 (pivot in ZDE): 90991 false / 1 true. Kind 2 (script trigger): 48993 false / 0 true. Kind 3: 0/7, kind 5: 4/4. Kind 2 = CallTrigger(SCR trigger) result: it checks SCR_IsValidTrigger (trigger+80 != 0, here 80a92ec8 so valid) then CallTrigger(trig,1) and uses its return. The kind-2 triggers seen are named 'TrigTest_PivotInBV' (cond 905d61c4, trig 905d6240, fn ptr 80a92ec8) and 'TrigTest_CountXS' (trig 905db4b0, fn 80a933cc). So the go condition is the RETURN VALUE of the compiled level script function 80a92ec8, which stays 0. Next: log the arguments and return value of CallTrigger (80117070) for these two triggers and trace into 80a92ec8 (module code) to see which sub-test returns 0.

## CallTrigger path decoded
CallTrigger (80117070) -> f_80117168 runs trig+80 (function pointer) via dispatch when SCR2CPP::IsEnabled (global r13-25480, =1 in our run, so compiled scripts are used). Result = the script function's return value r3. Over 140k calls the scripts return nonzero ~25% (fn 80152b94 etc.), but every TrigTest_PivotInBV / TrigTest_CountXS call returns 0 (60k calls through the enabled path). The trigger fn 80a92ec8 is module-0 code (REL, runtime address), not named f_80a92ec8 in the generated C (module code uses module-relative names). Next: derive module-0 load base from the loader log, locate that function in m0_*.c, read what it tests, and log the failing sub-call.

## TrigTest wrapper decoded (m0 base 80864a60)
- 80a92ec8 = f_c022e468 (m0_cold0098.c) -> f_c022c810: up to 5 items; import 607 list lookup, 650 = f_801711f0 (validity, always nonzero 60k/60k), 651 = f_80155514 = tail call to b_ZdePivotCollide. 651 returns 0 every time (60k/60k) for pivot (1046,1108,-977); item ZDEs e.g. 911a2928, 905ec5e0 are far away. So volume test right; the ZDE items fetched by import 607 (list 80f0ea30, idx 0..) are not the ones near the pivot, or their positions are stale. Next: compare ZDE list contents with Dolphin.
- Checked coordinator lead: no unknown-target/interpreter-fallback/unresolved-HLE messages in a 400 s run (only 2 speaker gaps).

## TrigTest items (this wake-up)
- The TrigTest_PivotInBV evaluator only ever iterates 2 distinct ZDEs (905eb7a0 box -26.8..2.0 / -15..6.3, 911a29e8 box -7..6.3 / -10..8.7, owner position about (530,126)): neither is near the pivot (1046,1108,-977), so every test is 0. The list returned by import 607 (list 80f0ea30) holds stale or wrongly placed volumes; Dolphin's equivalent list is still unread.
- Scripted Dolphin run (ddrive.py) stalls at 9 objects for 10 minutes and its screenshots grab the wrong window: Dolphin driving is not reliable now; use a savestate or the GDB stub next.

## Wake-up 21:20: list objects and script-object diff
- f_c022c810's 'list' (r29) is a per-object record holding one ZDE; each TrigTest instance tests only its own object's ZDE. Only 2 distinct ZDEs reach the overlap test (owner far from the pivot).
- Fresh MEM1 dump of ours in the stuck scene (dumped from the title DLL after 30000 overlap tests) vs the Dolphin alley dump (dol.bin): 337 vs 333 script objects (vtable 8052dd38). Field +1 flags: Dolphin has 300 with 0xf, ours 296; field +2 zero in 112 vs 108. The 4 missing objects are of the plain type (+1 = 0xf, +2 = 0). Their +3 ids look hash-like (Dolphin-only: 10112, 3, 5, 31635, 65363; ours-only: 1736, 24464, 7199, 36642). Heap pointers differ between runs, so +6/+7 comparisons are noise.
- Next: identify the 4 objects by the data they point at (name hash/ZDE) in dol.bin, then find which script load creates them.

## Wake-up 21:40: object kinds
- Grouping the 337 vs 333 script objects by the sub-structure pointers at +9..+12 does not isolate a missing kind: the pointers are heap addresses that shift between runs (e.g. 80f3a978 x80 in Dolphin vs 80e75f10 x80 in ours), and the +3 ids are hashes. Object-by-pointer diffing is a dead end; do not repeat.
- Next: compare by behaviour, not memory: log the sequence of script-load calls (names/hashes passed to the script/world loader) from boot to the pile art in both, and diff the sequences.

## Wake-up 21:44: string diff of memory
- ASCII strings in the Dolphin alley dump vs our stuck-scene dump differ only in script-variable names (pool order) and freed sound-stream names (*.sns in freed heap); no level, world or group name is present in one and missing in the other. Memory snapshots cannot show the missing level load; stop snapshot diffing.
- Next (needs Dolphin working): a call trace of the script and world loaders from boot in both.

## Wake-up 21:48: world callbacks
- Corrects the 13:25 note: p_Callback_LoadWorld (801693d4), LoadWorldList (801e6240), LoadWorldGroup (801e64d0) run 40 times in a full run (WOG 2510148f first, then WOLs, worlds like 25100de1, 2510148c, WOG 25100920/25100dd4, 60001c2c..., more worlds up to 51006dbb). All are called from 80070ce0 (the load thread).
- Every one of those 40 ids occurs in both the Dolphin alley dump and ours with the same count, so the same worlds are resident in both. The difference is therefore not which worlds load but what happens after: script object instantiation / activation. Next: trace SCR_New callers (scrnew lines already in debug.c via WII_RECOMP_EMIT_TRACE=801c7d48,80136974) and see which creator never runs in ours.

## Wake-up 22:00: script object field diff
- Compared the 337 (Dolphin alley) and 333 (ours) script objects (vtable 8052dd38) by their first 16 words with heap pointers masked. Word 3 is a live counter/state and differs in nearly every object, so the multiset diff is noise; no object shape exists only in one run (the odd ones, 0xbc/0x4 vs 0x15c/0xc, look like list headers with different sizes). Ruled out: static field diff of script objects. Next: dynamic only - trace what the main thread under 800a4a54 -> 80093100 calls each frame in ours vs a Dolphin breakpoint trace of the same function at the alley.

## Wake-up 22:04: SCR universe calls
- New trace hooks (WII_RECOMP_EMIT_TRACE=8010587c,801058b8,801058e4,8010839c,80106558) print the SCR universe calls. In a full run to the Earth scene: DestroyUniverse once, CreateUniverse once (instance hash 72002b9c, lr 801058a8), ReinitUniverse once (arg 9087710c) and then ApplyUniverse (lr 80092b68) every frame. No second CreateUniverse happens, so the game never switches to a level universe after the pile art; the single universe 72002b9c is the Earth one. Next: find who decides the universe hash (caller 80091b00 area: the universe name comes from a save/level variable) and what value Dolphin passes at the alley (needs a Dolphin breakpoint on 8010587c).

## Wake-up 22:16: universe hash is the same in Dolphin
- The universe is created from the engine config file (ViD_EngineProcessConfigFile, 80091ae8, lr 80091b04). Hash 72002b9c occurs once in the Dolphin alley dump and once in ours, so Dolphin also uses this one universe for the alley. Correction to the 22:04 note: a single universe is expected, the alley is a world inside it, not a second universe. Next: find which world/state selector (world id in the save or a script variable) chooses Earth over the alley; the world callbacks all loaded the same ids, so look at what activates a world (WOR_ activate/Enable natives, none called after 37 s).

## Wake-up 22:20: WOR natives list
- Only these WOR natives exist in the symbol map: LoadList_C 8016ac24, LoadGroup_C 8016ad28, LoadGroupMask_C 8016af4c, IsLoading_C 8016b098, FlushList_C 8016bd84, Reinit_C 8016be44, GetKey_C 8016be68, Ambiant/BackColor/Fog setters, PauseApply/UnPauseApply 8016c638/8016c704, MDFGet(ByID) 8016fae8/8016fbb4. There is no 'activate world' native: a world is live as soon as it is loaded, so the alley is not gated by an activation call. The Earth-vs-alley choice must come from which group a script asks for (LoadGroup args) or from MDF visibility (WOR_MDFGet*). Next: hook MDFGet/MDFGetByID (8016fae8, 8016fbb4) and log their ids and results in ours vs the MDF ids the alley needs.

## Wake-up 22:24: WOR_MDFGetByID calls
- New hook (WII_RECOMP_EMIT_TRACE=8016fae8,8016fbb4). A full run to the Earth scene makes only 5 distinct WOR_MDFGetByID_C calls, all from module script code: (0x1d,0) lr 80b054ac, (0x1d,0xd) lr 809218a8, (0x2e,0xa) lr 809300e0, (0x1d,0xc) lr 8091c958 (second one a minute later), (0x28,0xa) lr 80b8cc9c (later still). WOR_MDFGet_C is never called. These are model-file lookups by type/index; with so few, the scripts that would look up the alley's models (and the cart) are not running. Next: map those module lr values to script names (SCR::Apply names) to see which script runs last, and what it waits on.

## Wake-up 22:35: module callers of WOR_MDFGetByID
- The five callers map to module functions: f_c02a09f4 (lr 80b054ac), f_c00bcbcc (809218a8), f_c00cb64c (809300e0), f_c00b7dc0 (8091c958), f_c0328030 (80b8cc9c). The module has no symbol names, so these are unnamed compiled scripts. Next: instrument entry of those five (WII_RECOMP_EMIT_TRACE with the c0xxxxxx addresses) and print their callers (lr) to find the script wrapper / SCR name that runs each, then find which scripts for the alley/cart are absent.

## Wake-up 22:39: who calls the model-lookup scripts
- All five module functions (f_c02a09f4, f_c00bcbcc, f_c00cb64c, f_c00b7dc0, f_c0328030) are entered from the main DOL script runner (lr 80115ebc, or 809216cc/80921994 inside module code) on the main thread. f_c00b7dc0 then runs every frame (r3 object 80781c6c, r4 80dc2b90) - this is the one live per-frame script in the stuck scene; the others ran once at scene start. Heap addresses change between runs, so the SCR::Apply name hook (80116004) did not match them in a second run. Next: print the script name inside f_c00b7dc0's caller (object+8 string) in the same run instead of matching afterwards.

## Wake-up 22:57: module script r3 is not a named object
- Printing the name at r3+8/+24 for the five module script entries gave garbage: r3 (80781c6c, 8078349c, 80e5c540) is a script frame/context, not the SCR object, so names cannot be read from it. The c02a09f4 -> c00b7dc0 chain runs inside one script (c00bcbcc calls c02a09f4 at 809216cc which calls c00b7dc0 at 80921994). Hook removed. Next: read the SCR object from the caller of 80115ebc (f_80115d34 SCR_u32_Run args: r3 func, r4 proc, r5 rule) with WII_RECOMP_TRACE_RUNS=1, which already prints func words for every distinct run, and match c00bcbcc through the function words there.

## Wake-up 23:09: names of the running scripts (WII_RECOMP_EMIT_TRACE=80115d34,80116004 + WII_RECOMP_TRACE_RUNS=1)
- This works: runcount lines name each script. 103 distinct scripts run in the Earth scene, e.g. Univers_Init/Univers_Loop, ESM_Init/ESM_EnterMap/ESM_Loop (37k runs), MapStartup_Magma, GSTL_Go, GSTM_init, GST_HUD_Init, GST_Objective_In/Wa, GST_CannonBall_T, PJ_Rabbidz_*, PJ_BUGROB_* (end/reflex/ETAT_M/ETAT_D), SCamera_Init/SCamera_Main, CR_STATE_INTRO/GOTO_IN/SOMERSA/EJECTED/IDLE, CPr_*, CWII_*, CTRC_*, AEVT_TriggerTest, ActivatorTrigger (runs constantly), GFX_Init/GFX_WaitDeath, IA_Tuto_Lapin_In (ran once), Test_LB_Init/Test_LB_Play, MMB_Init/MMB_Loop, mf_MainTitleDisp.
- So the whole gameplay script set is alive, including the cart-ejection states (CR_STATE_*), tutorial (IA_Tuto_Lapin_In) and the camera. The game thinks it is in the Earth map's gameplay. Next: read what ESM_EnterMap (the map-entry script) is given: the map id/name argument (hash) vs the alley's map hash in Dolphin; likely the save/entry-point variable chooses Earth. Hook ESM_EnterMap's script params next.

## Wake-up 23:20: ES_Map_libs
- Both dumps contain the same map-script names (ESM_EnterMap, ESM_ExitMap, ESM_Entrance_Trigger_Launch__11ES_Map_libsFP15SCR_tt_Trigger_, MapStartup_MagmaMenu casts). ES_Map_libs/ESM are not in the DOL symbol map: they are compiled script-library code in the module, so ESM_EnterMap runs as c0xxxxxx code. Map changes are launched by an entrance trigger (ESM_Entrance_Trigger_Launch takes an SCR_tt_Trigger_), which fits the stuck-trigger finding: a cart/alley entrance trigger that never fires would leave the game in the Earth map. Next: trace calls into module functions whose imports include the trigger launch (use WII_RECOMP_TRACE_RUNS output for ESM_Loop's rule, then find which trigger ESM_Loop waits on and test its inputs).

## Wake-up 23:24: ESM counts
- In the run-count output ESM_Init and ESM_EnterMap stay at 4 for the whole run (5 runs each, all at scene start) while ESM_Loop keeps rising (1059 -> 7149 -> ...). So the map script enters its map once and then loops waiting; nothing ever re-enters or exits. The SCR::Apply 'script' lines carry no names (object+8 is flags), so names only come from the runcount lines. Next: print the rule/trigger ESM_Loop evaluates each pass (SCR_u32_Run r5 for ESM_Loop) with its first words and compare against Dolphin memory for the same rule object.

## Wake-up 23:28: script function objects
- The 134 distinct script functions seen by SCR_u32_Run have the name at +8 and word0 either 0 or a MEM2 (0x935xxxxx) link; word0 is a list link, not a compiled-code pointer, so a zero word0 on ESM_Init/ESM_EnterMap/ESM_Loop means nothing. Nothing in this list is level-specific (no alley/cart-intro name); the camera set (CU/C321/CDEAR/CR/CWII/CM/CCAM/CTRC/CC/CHP) is the generic gameplay camera stack, with CR_STATE_INTRO/EJECTED/SHAKED/SOMERSA/GOTO_IN being the cart ride states. Next: since the full cart-ride script set is registered, the missing part is the world content (ZDE/trigger objects) tied to the alley level file, not scripts: find which LoadList/LoadGroup request ids come from the module (ES_Map_libs) via WOR_LoadGroup_C args and compare with the BF directory listing of the alley level.

## Wake-up 23:32: WOR_IsLoading_C / WOR_GetKey_C are polled constantly
- Correction to the 37 s note: tallying (WII_RECOMP_EMIT_TRACE=8016be68,8016be44,8016b098,8016c638,8016c704 with WII_RECOMP_TRACE_TALLY=1) shows WOR_IsLoading_C (8016b098) about 2800/10 s and WOR_GetKey_C (8016be68) about 1400/10 s all through the stuck scene; Reinit_C and PauseApply_C are never called, UnPauseApply_C 6 times at start. IsLoading_C is f_8009d07c on the ViD object (806d9144): it reads obj+8216, which is 0 in both the Dolphin alley dump and ours, so IsLoading returns 0 in both: ruled out as the blocker. GetKey_C returns *(*(806d9144 or sda-25900)+12) (a world key). Next: compare that key value between the two dumps and find the script that polls it (it is called every other IsLoading) - a script waiting for the world key to change to the alley key.

## Wake-up 23:43: the current world key over time (hook worgetkey, WII_RECOMP_EMIT_TRACE=8016be68)
- WOR_GetKey_C returns, in order: 2510148c (first), b4100dc7, 7b0003c8, 60001c35 (final, stays for the rest of the run). All four are WORLD ids from the load callbacks, so the final Earth scene is world 60001c35. The key object is in MEM2 (ptr 911b5e24 in Dolphin, 91229384 in ours), outside the MEM1 dumps. Next: read the same key in Dolphin at the alley: find Dolphin's MEM2 mapping (size 0x4000000, next to the MEM1 view) in dmem.py and read rd(rd(806d9144+12)); if Dolphin's alley key differs from 60001c35, that world id names the missing level, and the script that sets the key (a world-switch native called with that id) is what never runs.

## Wake-up 01:02: blocked on the Dolphin MEM2 read
- Dolphin is not running and the scripted driver (ddrive.py) needs ~10 min and has stalled before, so the alley world key could not be read this time. Without MEM2 the key object (ptr 911b5e24 in Dolphin, 91229384 in ours) is unreachable in the MEM1 dumps. The ordering in ours: after GetKey becomes 60001c35 the load callbacks still bring in WORLD 25100de6, 9d0005ae, 25100a7b, 25100405 - those are the candidates for the alley world; the game never sets the key to any of them. Next: find who sets the key (a store to *(*(806d9144+12)); use WII_RECOMP store watch on 91229384) and from which script, then see which condition that script waits for.

## Wake-up 01:06: key follows the load order
- The four GetKey values (2510148c, b4100dc7, 7b0003c8, 60001c35) are in the same relative order as the WORLD callbacks seen earlier (2510148c, 7b0003c8, ..., 60001c35 ...; b4100dc7 earlier), so the world key looks like 'the last main world finished by p_Callback_LoadWorld' (f_801693d4 -> f_80168f30 / f_80168fc4 register it in the ViD list at sda-25900 = 806d9144). The store-watch hook is not wired to guest stores (store_watch only set in a debug branch), so a direct writer trace needs a build flag in the store macro. drive.log gets overwritten per run; keep one copy per experiment. Next: rerun the instr18 callback trace (WORLD ids in order) and mark which are followed by a key change, to see why worlds after 60001c35 (25100de6...) never become the key.

## Wake-up 01:10: load order against key changes (callbacks + worgetkey, one run)
- Order: WOG 2510148f, WOL x2, WORLD 25100de1/b4100dc7/2510148c, WOG 25100920 -> key 2510148c; WOG 25100dd4 -> key b4100dc7; WORLD 7b0003c8 -> key 7b0003c8; WOG 60001c2c/60001c2a/WOL 60001c2b/WOG 25100dd4, WORLD db009e7b, bd004ca2, 60001c24, 60001c35 -> key 60001c35. After that a last burst loads WOG b4100e99 + 25100dd8, WOL 51006dbd/720028c8/9d0005b0/b4100ea6/25100e03 and ~25 WORLDs (25100de6, 9d0005ae, 25100a7b, 25100405, 1b008720, 370064a7, ..., 51006dbb) with no key change. So in the earlier three steps each key change came right after a script requested a WOG group and its WORLD finished; the final burst (the alley: b4100e99/25100dd8 group) is loaded but nothing marks it current. Next: find what makes a loaded world current (the key setter) by reading f_80168f30 / f_80168fc4 (called from p_Callback_LoadWorld) and see if the final worlds take a different path (e.g. skipped because a condition on the group/flags fails).

## Wake-up 01:26: f_80168f30 / f_80168fc4 are not key setters
- f_80168f30 is the WOR object constructor (three sub-lists at +4/+24/+44, ViD register call f_800a4820 on the ViD object, fields +64..+88 zeroed) and f_80168fc4 its destructor, so neither sets the world key. The key (rd(rd(806d9144+12))) is written elsewhere, probably by the ViD current-world bookkeeping (f_800a4820 and neighbours at 800a48xx, 800ae884, 800aec74 which p_Callback_LoadWorld also calls with the ViD object). Next: read f_800aec74 and f_800ae884 (called with sda-25900 right after the world is built) and see which writes obj+12's target.

## Wake-up 01:30: no key setter in the ViD slot helpers
- f_800aec74 is a ViD slot allocator (entries of 164 bytes, f_800ae884 = base + idx*164 + 22520), not the key setter. The page-fault watch in memory_watch.c can catch the first write to the key object's page but does not know the writing guest pc and re-opens the page after one fault. Next: add an env-selected 'writer log' to memory_watch.c's watch_fault (print cpu.lr and the faulting offset when it lies in WII_RECOMP_WATCH_PAGE..+0x1000, then re-protect), aimed at the key object (rd(806d9144+12), 91229384 in ours), to catch each write to the key and its guest caller.

## Wake-up 01:34: writer-log design
- watch_fault (memory_watch.c:182) only has the faulting offset; cpu.lr is a global so printing it there is possible, but the key object's address is only known at runtime (read from 806d9144+12), so the log needs a runtime arm: in the worgetkey hook (debug.c) call watch_range(keyptr, 4096) once and have watch_fault print cpu.lr plus offset when the page matches. Not built yet; a page also holds other data, so expect noise. Still open.

## Wake-up 01:38: write trace on the page of the key object (built: watch_trace_hook in memory_watch.c, keywrite in debug.c, armed from the worgetkey hook)
- Page writes seen near the key changes: lr 800a49bc (a ViD routine, repeated many times, mostly noise from the same page), 8006477c once before 7b0003c8, 8009fa1c once after 60001c35. 800a49bc is next to f_800a4820 (the ViD register call the world constructor makes), so the key is probably set by the ViD list code in 800a48xx-800a4a00. Next: read f_800a49bc's function and the writer around it; see which condition lets the later worlds skip it.

## Wake-up 01:50: writer names
- The writers seen on the key page are ViD::Render (800a4960, constant noise), TOOarray::Destroy (80064750) and ViD::ModifierApply (8009fa00). None is a key setter, and f_800a4820 is ViD::ResetRenderParams. So the page is shared with render data and the trace did not isolate a key write; the key may be set by a write the page watch missed (the watch re-opens after each fault, and Render writes first). Next: trace statically instead: grep generated code for stores to offset +12 targets read by f_8016be68 is too broad, so instead hook the reader side: read f_8092fe48's caller (the script that calls GetKey) and what it compares the key with.

## Wake-up 01:54: GetKey caller
- The caller of WOR_GetKey_C (lr 8092fe48) is module function f_c00cb104 (c00cb3e8 inside it). Next: read it to see what it compares the key against.

## Wake-up 01:58: f_c00cb104 is a menu/scene state machine, not a key compare
- f_c00cb104 is a big module state machine on a global singleton (import 606; fields +7868 current state, +7872 next state (-1 = none), +7884, +7892, +7900 flag, +7904, +4468/+4472 value, 5107 compare). It sets state 64 when [+4472]==5107 and otherwise tests transitions through f_c00cace0(state). So the thing waiting is a scene/state manager whose next state (+7872) stays -1: it never gets a request to leave the current state. Next: log the singleton's +7868/+7872/+4472 per second in ours, and find who writes +7872 (the state request) - in Dolphin it must be set when the cart intro is done.

## Wake-up 02:02: state of the game singleton 80cdf8f4 (sampled in f_c00cb104 every 600 calls)
- Singleton 80cdf8f4 (the same object whose r8/r9 80cdf8f4 appeared in WOR_LoadGroup_C). Sequence of [+4472] (the current game/map id): 6 -> 1 -> 5 -> 5101 (final, stays). [+7868] state: -1 -> 60 -> -1 -> -1 -> 22 (while 5101) -> -1 again; next [+7872] always -1; flags +7900/+7904 toggle per phase. The code branches on [+4472]==5107 (sets state 64 and flag +7904=1): ours ends in 5101, never 5107. If Dolphin's alley has 5107 (or another id), the id advance 5101 -> 5107 is what is missing; it is probably written when a world group finishes (the group ids 25100dd4/dd8 etc.). Next: find who writes +4472 (value 5101 vs 5107) - read Dolphin's 80cdf8f4+4472 at the alley (MEM1, readable from dol.bin offset 0x4cdf8f4+4472).
- Dolphin alley dump at 80cdf8f4: 4472 5101; 7868 -1; 7872 -1; 7900 0; 7904 0
- CORRECTION: Dolphin's alley dump has [+4472]=5101 too (st -1, nxt -1, flags 0). So the singleton matches Dolphin: 5101 is the alley/level-1 id, ours is in the right game state. The 5107 branch is not the blocker. The difference is therefore below the state machine (world content or the script triggers), consistent with earlier findings.

## Wake-up 02:20: the whole game singleton matches
- Diffing 9000 bytes of the singleton at 80cdf8f4 between Dolphin's alley dump and ours (stuck scene): 35 words differ, all of them MEM2 string pointers (922fd... vs 92264...). Every state field is equal (+4468 -1, +4472 0x13ed=5101, +4476 5, +7884 0x13ed). So the high-level game state is identical to Dolphin at the alley; ours is NOT in a wrong map. Whatever differs is below it: the 3D world/object content (Dolphin ~496 object matrices vs 14) and the cart/pivot trigger. Next: pick the objects drawn: compare draw counts per frame and the world list of ZDE/objects instantiated in the active world (WOR_* per-world object arrays) between the dumps.

## Wake-up 02:24: global data diff is noise
- Diffing the small-data/BSS range 80530000-80700000 (non-pointer words) gives 6510 differing words, but they are counters, RNG/timer values, float jitter and a NAND path string only Dolphin has ('/title/00010000/.../data' at 8058a258): not usable as a lead. Raw global diffing is closed; only behaviour traces (what the world content does per frame) remain. Next: count per-frame calls into object update (SCR::Apply, OBJ update) in the stuck scene vs. a Dolphin run to see which object classes are not updated.

## Wake-up 02:28: script objects have no MEM1 names
- Script objects (vtable 8052dd38) carry only one MEM1 string pointer (+32), which is a pool variable name, not a script identity; names live in MEM2 so the 337-vs-333 difference cannot be resolved from the MEM1 dumps. A MEM2 dump of Dolphin (dmem.py find_mem2) would be needed, which needs the unreliable scripted driver. Ruled out: MEM1-only comparison of script objects.

## Wake-up 02:32: no Dolphin MEM2 data on disk
- Checked: no Dolphin savestate exists (only game saves slt_*.sav), and dol.bin is MEM1-only. A MEM2 dump of the alley needs a live Dolphin run to the cart start (the ddrive.py scripted run has stalled at 9 script objects before). A hand-made savestate at the alley (F1 in Dolphin) would unblock all MEM2 comparisons: script names, world key and objects. Needs one manual play-through, so it is parked; continuing with ours-only behaviour tracing.

## Wake-up 02:36: Dolphin MEM1+MEM2 dump driver (rabbids-tmp\ddump2.py, outside git)
- Wrote ddump2.py: launches Dolphin with the copied saves, polls the script-object count and dumps MEM1+MEM2 when it reaches 330. A 300 s run sat at 12 objects (never left the early screens), the same stall as ddrive.py: the synthetic input does not pass the early screens now. Still needs one manual run: start Dolphin by hand, reach the alley, then run a dump-only script (no input) to grab MEM1+MEM2.

## Wake-up 02:43: Dolphin scripted run, new findings
- The scripted run stalls on the title (needs A+B: fixed with dctl 'ab') and then on the name entry screen: the OK tick lights once a letter is typed but our synthetic click on OK (0.89,0.76) does not register, because Dolphin's pointer (mouse->IR) lags/clamps and the hand cursor shows at the last typed key. So input never reaches the alley (12 objects). Fix idea: use Dolphin's own save (copy slt_*.sav is already there but the name screen shows anyway, i.e. the game was started with a new profile) or send a keyboard/pad mapping instead of the mouse for A (Dolphin wiimote 'A' bound to a key via the dolphin-user Config). Parked; still needs a manual F1 savestate at the alley.

## Wake-up 03:07: Dolphin input check
- Dolphin's WiimoteNew.ini maps A to mouse click 0 and the pointer to the cursor, so keyboard-only play is not available; the name-entry OK needs the pointer exactly over the tick (0.88,0.76 of the window) and a click with the pointer already settled. Untried: send two cursor moves (jiggle 1 px) before the click so Dolphin's IR updates, and use Dolphin's 'File > Load State' with a state made once by hand. No code change this wake-up.

## Wake-up 03:11: cursor jiggle on name entry did not work
- Tried moving the cursor in small steps to the OK tick: in one try the hand ended at the far right edge (x scale ~1.2 off, so the window rect used for clicks is not Dolphin's IR area), in the next the pointer stayed on the keyboard and the scan reported -1 (Dolphin memory not found, i.e. the scan lost the process base after the restart). Scripted Dolphin driving is abandoned: next step is a manual savestate (user) or a pure ours-only trace. Not repeating this route.

## Wake-up 03:22: who writes ViD+12 (the current-world pointer the key is read through)
- Static scan of generated code for 'wr32(r+12)' right after a sda-25900 (ViD) load: the only direct ViD+12 writers are b_LoadList_FlushWorlds (8009ba14 region, part0013.c:1560, writes r14 = 0: it CLEARS the current world when that world is flushed) and the unrelated WOR_Ambiant2Set_C (8016c0fc/8016c168) and IFVSeti, which write other fields. The setter that makes a loaded world current is therefore not a +12 store next to a ViD load: it goes through a helper (r3 returned by a call) - the earlier counting suggests it is the f_8009f6ac/8009f784/8009f858 family called from cold0048 (14519-14550, lr 802018e8/80201900/80201950), which store a result into obj+12. Next: check whether those three ran for the alley worlds (hook 8009f6ac,8009f784,8009f858 with EMIT_TRACE and the tally).

## Wake-up 03:26: 8009f6ac/784/858 ruled out
- Those three are ViD::po_ModifierFindByRank/ID/WorldID called from EVE::ComputeObjParamsTrl (event parameter computation): unrelated to the current world. The ViD+12 'current world' pointer has only one direct writer in the static scan (FlushWorlds clearing it), so its setter is probably in module/AI2CPP code or via memcpy-style struct init; or the key is not at ViD+12 deref in the way assumed. Next: dump ViD (806d9144 deref) +0..+64 in ours (and compare to Dolphin MEM2 impossible) and look at what WOR_GetKey_C (f_8016be68) actually reads, by reading its code, before hunting more writers.

## Wake-up 03:30: found the current-world setter: LoadList_End (f_8009c30c, cold0036/part, offset ~8009c394)
- WOR_GetKey_C (f_8016be68) is just *(*(ViD+12)+0): ViD+12 points at a world object whose first word is the world id. In LoadList_End (8009c30c) after compacting the list (r3 = list, +16 count, +20.. world pointers): 'if (list nonempty) { if (ViD+12 != 0 || list+8760 != 0) { ViD+12 = list[count-1 (index r4)]; list+8760 = <old r0> } }', i.e. the LAST world in the list becomes the current one, but only when the list-end runs with a non-empty list. Earlier runs showed LoadList_End and FlushWorlds only twice, and world ids 2510148c, b4100dc7, 7b0003c8, 60001c35 each appeared as the key, so each of those lists ended that way. The alley world would need a list whose last member is the alley world; WOR_LoadGroup_C always returns an empty list ('normal'), so the alley world must come through another list/LoadWorld request that never happens. Next: hook LoadList_End (8009c30c, EMIT_TRACE) printing list count and each member's id (rd32(*(member)+0)) for every end, and count the Dolphin side by reading the same list at 806d9144+8812+... not possible; first see in ours which lists end with which members.

## Wake-up 03:34: LoadList_End calls (hook at entry of f_8009c30c, prints list members as ptr/worldid; 420 s run)
- Only 4 list ends in the whole run, list = ViD object 806d9144 itself (+20 count, +24.. member ptrs; compaction zeroes holes):
  1. n=3 key 0: 25100de1, b4100dc7, 2510148c
  2. n=4: b4100dc7, (hole), 25100de1, 7b0003c8
  3. n=7: b4100dc7, 25100de1, (hole), db009e7b, bd004ca2, 60001c24, 60001c35  -> key becomes 60001c35 (last)
  4. n=19 (first 12 shown): b4100dc7, 25100de6, 9d0005ae, 25100a7b, 25100405, hole, 1b008720, 370064a7, 9d005d4e, 49010b51, ad00352b ...
- Nothing after list 4: no 5th list ever ends, so no later group's worlds become current. In Dolphin the alley must be reached by another LoadList_End (after the cart-start trigger or the pile art). Next: what starts a list (LoadList_Do 8009d1a0 / b_LoadList_RegisterWorlds) and what makes it end: log LoadList_Do entries and its pending request count to see whether a request is queued but never ended (stuck loader) in ours.

## Wake-up 03:52: RegisterWorlds/LoadList_Do counts
- A 420 s run: b_LoadList_RegisterWorlds (8009bb18) is entered exactly 4 times (r4=0,1,1,1; lr 8009da90 once then 8009c788) and f_8009d1a0 4 times, matching the 4 LoadList_End calls. So the loader is not stuck: it processes every list requested, and only 4 lists are ever requested. The alley list is simply never requested, i.e. the request is issued by script/game logic (the trigger that fires on the cart start) and not by the loader. This returns the problem to why the cart-start trigger/script step never runs: nothing in loading is wrong. Next: find what requests list #1..#4 (lr 8009da90 / 8009c788 chain up to WOR_LoadGroup_C callers) and which script should issue a 5th WOR_LoadGroup_C(alley group) - search the module for the group id by scanning module data for 4-byte ids that the callbacks printed (e.g. 25100dd4/25100dd8) used as WOR_LoadGroup_C args, then look at the function referencing them.

## Wake-up 04:08: who requests the world lists
- All three WOR_LoadGroup/LoadGroupMask/FlushList callers (809e6bd0, 809e6d9c, 809e6e54) are inside one module function, f_c0181ed0: a map-startup state machine on the game singleton. It switches on a state from import 474 (1,2,3,default), and its load calls take group ids from a per-map table: f_c0228e84(map id = [singleton+4468]) returns an index, entries are 24 bytes with group ids at +64/+68/+72. Map id in the singleton is 5101 in both ours and Dolphin's alley dump, so the same table row (the alley map) is used in both; the 4 lists we get are the alley row's groups (25100dd4/dd8 family), loaded fine. This means the world content for 5101 IS loaded, and the 'Earth' key 60001c35 may be just the last list member and not a wrong world. Next: stop treating the key as the missing level; the real difference must be in what runs after (the object/trigger activation) - go back to the TrigTest_PivotInBV / ZDE flag +38 bit 2 / b_OBJCanApply path and compare the ZDE records of the alley world (ids from list 4: 25100de6, 9d0005ae...) between ours and Dolphin by id.

## Wake-up 04:12: no new data
- Audio dry-outs and boot time are already explained (see 13:45 and the 'Audio dry-outs' notes: they follow the game's own load stalls; ring already raised to 150-400 ms). Remaining plan unchanged: compare alley-world ZDE records by id (list-4 ids 25100de6, 9d0005ae, 25100a7b, 25100405) between ours and Dolphin; needs a Dolphin MEM2 dump (blocked on a manual savestate).

## Wake-up 04:16: map-startup state machine (f_c0181ed0) state changes, 420 s run
- State from import 474 changes only 10 times: 0 (map id at singleton+4468 = 6, the first request) -> 2 -> 3 -> 0 -> 2 -> 3 -> 0 -> 2 -> 3 -> 0, with +4468 = -1 (no pending request) from the second step on. So after the first map request (id 6) the machine just cycles 0/2/3 for three rounds (the three map loads: 6, 1->5 style ids seen in the singleton +4472 earlier) and ends in state 0 with no request pending; it never gets a new map request (+4468 stays -1). Correction of 04:08: +4468 is the PENDING request (-1 = none), +4472 the current map (5101). So the alley map 5101 was requested and entered; the next request (e.g. to start the cart ride map) must be written to +4468 by script and never is. Next: find writers of singleton+4468 (wr32 (r+4468)) in module and main code and see which one never fires.

## Wake-up 04:34: no map change is ever requested after the first
- Writers of singleton+4468 (map request): f_c0181e00 (init, writes 6), f_c0228f00 (MapChange(r5 = map index or -1, r6 = map name id searched in the table at +64, r7 = flags -> +4480)) and f_c022973c / f_c00cb104 (reset to -1). Hooked f_c0228f00 in a 420 s run: ZERO calls. Its only 4 callers are f_c00b846c, f_c00ba464, f_c0129c40, f_c012e3d0 (module script code). So the script step that asks for the next map (after the first map 5101 is entered, i.e. the cart-ride map or alley level) never calls MapChange. Next: hook those four callers' entry (print r3.. and lr) to see which of them is entered and which condition inside blocks the MapChange call (likely a trigger/flag test like the pivot test).

## Wake-up 04:45: none of the four MapChange callers is ever entered
- Hooked entry of f_c00b846c, f_c00ba464, f_c0129c40, f_c012e3d0 (420 s run): no hit at all. They are not on a script rule that runs; they are probably reached through a SCR function/event table (indirect) that fires on a specific game event (e.g. 'cart ride start' / mini-game end / entrance trigger). Next: find who references them: search module data/relocation tables for their addresses (c00b846c etc. as module offsets 0xb846c...) and the script function names (name table near them) to learn which event/trigger each is bound to, then see if that event source is ever raised.

## Wake-up 04:56: how the MapChange callers are reached
- Static references in module code: f_c0129c40 is only tail-called from f_c012d0e0, f_c012e3d0 only from f_c01365c0; f_c00b846c and f_c00ba464 have no direct callers (the 0xba464 hit in f_c0104750 is a rodata string address, not code). So all four are script entry points reached only through the script function table (SCR::p_Callback_LoadFunction resolving a name hash to a code address, then SCR_u32_Run). They never run because no live script rule calls them, i.e. their owner scripts (the 'start the ride' / map-exit scripts) never start. Next: print for each of these four code addresses which script name hash maps to them (hook SCR::p_Callback_LoadFunction f_801.. result registers) to learn the script names, then find the trigger/event that starts those scripts.

## Wake-up 05:00: no pointers to the MapChange callers
- Searched the stuck-scene MEM1 dump for the runtime addresses of the four callers (8091cecc, 8091eec4, 8098e6a0, 80992e30) and the two intermediate functions (80991b40, 8099b020): no pointer to any of them in MEM1, and the module export table (m0_exports, 19019 entries, every function) lists them like all others, so it says nothing. The tables that bind script names to code must be in MEM2 (outside our dumps) or be resolved by name hash at script load (SCR::p_Callback_LoadFunction). Next: hook the resolver itself to print (name hash, resolved address) pairs and check whether these four addresses are ever returned; if they are never resolved, their scripts are never loaded; if resolved but never run, the rule/trigger step is the blocker.

## Wake-up 05:04: script resolver trace (wrapped f_c00fedbc: hash in r3 -> code address; 420 s run)
- 324 resolutions total (all from SCR::p_Callback_LoadFunction, lr 8011105c), returning small stubs (tail-call into the real function, e.g. hash 7b000553 -> off bcf5c -> f_c00bcbcc). The MapChange callers' stubs (f_c012d0e0 -> f_c0129c40 and f_c01365c0 -> f_c012e3d0) are NEVER returned; the other two (f_c00b846c, f_c00ba464) have no stub at all. So the scripts that contain the map-change step are never loaded: their function hashes are never requested, i.e. the level script data that references them (ZDE/script 'LOA' refs inside the alley level files) is never read/instantiated. Combined with 'only 4 world lists ever requested': the alley level content never reaches the script loader. Next: print each resolved hash with the loader context (who calls p_Callback_LoadFunction: the LOA_tt_Ref's file/group id) and look for which group's scripts are loaded; the missing ones belong to a group whose load request is absent - compare with the group ids the map table row for 5101 lists at +64/+68/+72 (f_c0228e84 result) to see if a group is never requested.

## Wake-up 05:15: the map table (singleton 80cdf8f4, 67 rows, 24-byte stride, name id at +64)
- The table base is 80cdf8f4, i.e. the r9 argument of WOR_LoadGroup_C: the same table is passed as the world list for the groups. Rows (index: id at +64, +68, +72 = pointer into a 80ba.... data block): 0:0x1388 1:b4100ea9 2:60001c2c 3:b4100ea7 4:0x13ec 5:0x141e 6:0x1450 7:0x1482 8:0x14b4 9:2a01f77d ... 22:25100dd3 24:25100dd2 25:25100dd1 36:25100dd5 ... (67 rows). The start map index is 6 (id 0x1450 = 5200). So +4468 = 6 is a ROW INDEX, not the id 5101 (correction of 04:34: +4472 = the current row index, the 5101 seen in dumps is a different field). Rows 22/24/25/36 (25100dd1..dd5) are the alley-family world ids (alley groups are 25100dd4/dd8 loaded at boot). Next: find which row index is the alley/cart map and which script writes +4468 for it (MapChange r5 = row index, or r6 = id searched in +64): a call MapChange(-1, 0x25100dd?,...) is what must happen; since MapChange is never called, find the script holding that constant (search module code for the immediate 0x25100dd1..dd5 loaded with lis 0x2510 + 3537..) and look at its enclosing function.
