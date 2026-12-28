# IZ2S 0.7.0 — experimental Split runtime

This branch keeps the existing hidden Split entry point. It does not change the
normal homebrew handoff, install a second menu, or require a new KaiHEN build.

The launcher prepares two separate runtime instances. Each has its own image,
startup deadline and frame slot. The compositor can consume an application
frame from a CPU buffer or a Vulkan readback. The two paths compete for the
same slot within one pane. No slot is reserved while waiting for a GPU callback.

If the loader reports E606 after releasing a failed reservation, the next poll
can request a new placement using the same verified module. Retries stop at
256 attempts, cancellation or the preparation deadline. Other errors and
incomplete cleanup are terminal. The log records the number of attempts.

## What is isolated

Each NRO has a runtime instance, guest mappings, service state and frame
mailbox. The foreground launcher owns composition, input routing and
shutdown. The runtimes share a host process. They are not a security
boundary for untrusted apps. The worker decodes an application command
against its own virtual address space. Adding a format, shader operation
or service here benefits any app using that interface. The renderer does
not select behavior by application title.

The 0.5.0 IZA path could compose applications that produced frames using
the launcher interface. An unmodified NRO can instead own its display
queue and wait on device completion. Putting each NRO in a separate memory
region alone would not produce two streams of frames. Split must service
those queues, return completion signals and present both frames. A larger
snapshot budget helps only if an otherwise supported operation needs it.

## Per-pane startup limits

Build 125 keeps 30 seconds for initial placement and preparation. Once a
guest starts, its own timer can renew when it accesses new memory. A slow
application can continue initializing while its neighbor draws. A sustained
cancel chord remains available throughout startup. The normal launcher and
standalone NRO path are unchanged.

* Count only successful single-page guest CPU transfers. One bit per
  4 KiB page bucket takes 32 KiB per instance. Collisions undercount.
  Permissions, faults and mappings follow the ordinary access path.
* The first 256 distinct buckets and each further group of at least eight
  advance the idle timer. Reads of the same pages cannot extend it.
  The idle allowance starts at 30 seconds and becomes 60 seconds at
  4096 observed buckets. Even steady growth stops at 300 seconds of
  uninterrupted foreground startup. A complete frame wins at the boundary.
* The frame mailbox uses four bytes of existing padding for a counter.
  Its size and file channel offset are unchanged. The first frame seals
  the counter. Older producers that report zero retain the 30 s limit.
  The count is a heuristic. It cannot establish that a menu is usable.

In the build 125 controller test, the left pane timed out while drawing
into an already initialized buffer. Build 126 distinguishes writes from
different code pages. A successful CPU fetch selects a short tag for the
current grant. The tag is mixed with the destination page for statistics
only. Repeating a pass gives no additional credit. A new pass can make
progress on the same buffer. Neither the idle allowance nor the upper
limit changes. Reads and instruction fetches still count by page alone.

In two build 126 Linux/QEMU tests, the first joint presentations were
374 and 341. Each run received 4 left and 15 right readbacks.
OunceShell acknowledged the short A tap after release. Cheese read X
after a focus change. These times reflect guest execution under QEMU.
The host simulates the launcher's Vulkan calls. A separate desktop
replay composites the two captured images. Neither test measures the
hardware's display path or input latency.

In a separate instrumented build 123 run on Linux/QEMU, Cheese first drew
after about 42 seconds, with a 37 second interval between the last report
and that frame. OunceShell drew after about 227 seconds. The test used
unmodified guests with a longer host-only timeout. These observations
motivated the grace period. They do not measure console speed.

## Execution and display

Build 52 batches register arithmetic, zero fills and contiguous 32-bit
pixel operations within the Split interpreter. Unknown instructions, changed
loop conditions and page boundaries fall back to the ordinary interpreter.
The guest memory checks remain in effect. Detailed tracing disables batching.
Build 53 also handles flag-setting comparisons, conditional comparisons,
MOVZ and conditional branches. Scalar MOV copies individual vector
lanes without changing floating point flags.
Build 54 adds bounded contiguous copies of packed pixels with optional
opaque alpha. Overlapping regions, other strides and page crossings use
the normal decoder. Build 55 corrects the signed offset of the store
instruction in this path. **Do not run the intermediate build 54.** It
shifted each copied run by one pixel. The optional longer observation window is host-only.
It does not change the console's first-frame deadline.

Build 56 can follow short register-only loops, including B, CBZ/CBNZ
and TBZ/TBNZ
inside one freshly checked executable page. A block lasts at most one
64-instruction quantum. The interpreter checks cancellation between
instructions and returns to the regular decoder for memory operations,
other pages and the specialized pixel paths.

The virtual graphics service tracks channel ownership by guest and session.
A channel must be allocated and mapped before it joins a scheduling group.
Legacy clients retain their Maxwell profile. Extended GSV queries select
a virtual C797 device with a bounded CPU interpreter per guest. It cannot
render arbitrary Ampere command streams or run general compute shaders.

The linear mapping test uses the same virtual address in both guests.
Each client registers its own pages and keeps them mapped while its CPU
surface changes. The second event tracks map, kind confirmation and unmap.
A valid request needs a live VM, a registered client range, page alignment
and a free interval in the small-page window. A mapped range remains busy
until its exact mapping is removed or the client shuts down.

The test exercises guest address translation and window presentation
independently. It does not submit a draw to a GPU. Build 58 also checks that a
channel cannot request a signal before the ring is ready. Its read-only
signal address belongs to the imported GPU and to the channel's allocated
Host1x syncpoint. The GPU sees the guest counter and GSV polling sees the
host completion counter. The CPU display timeline uses a distinct ID.
Build 59 decodes class selection, flush, a single-word semaphore release
and the submission tail for a bounded C797 batch. Validate all methods
and resolve all destinations before writing. Only a successful submission
advances the producer counter. A rejected batch sets the channel error
event and leaves its counter unchanged. Build 59 handled completion only.
See the restricted CPU triangle path below for the current implementation.

Build 60 supports both lengths of TBL and TBX vector table lookups,
including wraparound at V31 and aliased inputs. It leaves the ADD + DC ZVA prefix intact when the short branch
decoder returns to a bulk zero loop. The ordinary decoder still checks
the full sequence, remaining budget, alignment and page ends.

The virtual C797 queue accepts up to 16,384 words per submission across
at most sixteen entries. Each channel owns independent render state, root
tables, compute windows and macro storage. The bounded macro interpreter
handles register operations for context setup and clips execution to 2,048
instructions per batch. All mailbox settings live in the guest model.
No hardware configuration requests leave the model.

Constant-buffer uploads and completion writes use linear guest mappings.
The decoder stages the context and validates the complete packet stream
before the first write. A write failure stops the remaining writes. There
is no rollback of a write already committed by the memory backend.
Draw support is limited to the 2D triangle and texture subset described below.
Predicated macros, general shader execution and arbitrary DMA are unsupported.
The virtual device only handles known guest command streams. No physical
device is accessed. The local extended-query diagnostic is excluded.

### Compatibility limits

The build 132 focus test runs unmodified NROs on Linux/QEMU using the
per-pane startup limits above. Earlier diagnostic runs allowed extra
startup time. The hidden entry remains unchanged.

| Application pair | Evidence | Still unverified |
| --- | --- | --- |
| IZ2S Cheese 0.9.6 + Brewstore 1.2.0 | Both images changed during overlapping presentation, most recently in build 99. | Menu interaction in Brewstore. |
| IZ2S Cheese 0.9.6 + OunceShell | Builds 126 and 132 delivered A to OunceShell and X to Cheese. The SD directory and Catalogs opened. Both panes refreshed and both workers joined under the ordinary startup policy. | File modifications and simultaneous input. |
| KaiTube + Cemu | In build 120, D-pad Down and Up moved the KaiTube selection from Home to Search and back. Cemu showed a dialog. Both produced nine frames and shut down cleanly. | Cemu input and interactive speed. |
| KaiRadio + Switchfin NX2 | Build 124 passed the earlier instruction stops. Both apps later stopped on a guest read in the offline test. KaiRadio had no image and Switchfin had one solid frame. Build 128 paired KaiRadio with OunceShell. KaiRadio again stopped without a frame, while OunceShell produced 546 readbacks. Build 127 corrected offline socket errors. In build 128 Switchfin accepted the new memory views but a three-entry graphics submission failed alongside Cheese. In build 132 the depth clear passed and the next failure was a shader buffer descriptor macro. In build 133 the macro finished and the draw failed in a fragment program. | Both menus and input. |

These tests do not establish interactive speed or console compatibility.
A first frame can be a splash screen or an error dialog. Host diagnostics
are excluded from the portable renderer.

Builds 105 and 108–124 also ran the launcher loop with unmodified Cheese and OunceShell
under QEMU at the normal 30-second first-frame deadline. Both guests
started but timed out before presenting. Both instances were released
and the owners joined. The longer offscreen tests do not reproduce that
deadline. With extended observation, isolated input probes sent X to Cheese,
released it, then sent A to OunceShell and released it. The other pane
remained neutral. These runs used the same unmodified binaries.

| Build | Cheese first frame | OunceShell first frame | Readbacks, left / right |
| --- | ---: | ---: | ---: |
| 108 | 101 s | 520 s | 4 / 19 |
| 109 | 81 s | 455 s | 4 / 18 |
| 110 | 98 s | 451 s | 4 / 20 |
| 111 | 93 s | 480 s | 4 / 19 |

These are single Linux/QEMU observations under varying load. They do not
establish a startup speedup or indicate how quickly the console can run
either application. The input tests above use the offscreen driver.
The launcher starts with focus on the right unless the user changed the
preference. A left-pane probe must explicitly select the left pane.

The build 110 live controller test also ran with an extended host-only
deadline of 900 s and simulated launcher Vulkan calls. The unmodified
Cheese and OunceShell pair appeared together at presentation 599. Both
uploaded again. The overlay changed focus to Cheese and X opened Catalogs.
OunceShell stayed on its home screen. The run recorded 4 and 36 readbacks,
released both graphics instances and joined both workers. The standard
30 s launch test with these same bindings still timed out on both panes.

With the same extended deadline, build 112 reached joint presentation
610. A reached only OunceShell and opened the virtual SD directory.
After release the overlay selected Cheese. X reached only Cheese and
opened Catalogs. Both panes refreshed (4 and 20 readbacks). The workers
joined and the graphics instances were released. The underlying network
library logged a failure acknowledging a shutdown interrupt despite
the successful launcher return. The standard 30 s run also logged it.

In build 113 the two control fixtures passed with the normal deadline.
The network interrupt error was absent in their logs and in both
the standard and extended tests of Cheese and OunceShell. The two
extended runs used the same unmodified pair and simulated Vulkan front
end. They had different input outcomes.

* With A held for 90 launcher polls, OunceShell showed no visible change
  in the file area. The conditional X test did not run. The pair appeared
  at presentation 534. Only the right pane refreshed afterward.
* Holding A until a change, two additional uploads or a test limit
  opened the virtual SD directory after 889 polls. After release, the
  overlay moved focus to the left. X opened Catalogs in Cheese. The pair
  appeared at presentation 589. Both panes refreshed and the test
  recorded 4 and 21 readbacks.

Both runs closed cleanly. The long presses were diagnostic only.
The launcher never synthesizes a held button from a short tap. A host
upload is not proof that a guest consumed a controller sample. The
standard 30 s run still timed out on both real applications.

Build 114 presented the same unmodified pair together at presentation
555 in the extended QEMU test. Both panes refreshed (4 and 46 readbacks).
The right pane did not open the directory after A for 90 polls. Its
file area remained identical. The test changed focus at its cutoff.
X for 120 polls opened Catalogs in Cheese and both instances closed
cleanly. The fixture results below do not establish reliable short
presses in these applications.

The build 115 controls presented together and refreshed under the stock
deadline. The controller fixtures also recorded three presses and releases
per guest with no extra buttons. In four instrumented runs of the original
Cheese and OunceShell pair (114, 115, 115, 114), elapsed time from the first
sampled CPU dispatch to the 110 million instruction milestone in Cheese
went from 18.7–19.2 s to 13.6–15.6 s. The corresponding 10 million
instruction milestone in OunceShell went from 14.3–14.7 s to 7.6–8.5 s.
These are approximate QEMU progress samples under varying load. Both guests
still missed the 30 s deadline in all four runs and in a separate ordinary
build 115 run without this instrumentation.

In a separate extended run of build 115, both applications appeared
at joint presentation 436. Both refreshed (4 and 47 readbacks).
OunceShell again showed no change after A. The pad trace contained
no read receipt for that action. X opened Catalogs in Cheese after
switching focus. Both workers then joined normally.

Build 116 ran under QEMU with two unchanged NROs.
The two controller fixture runs each recorded three taps and releases
per guest, no extra buttons and five receipts after button release.
The extended pair reached joint presentation 399 and refreshed both
panes (4 and 39 readbacks). A was visible to OunceShell for 1762 ms.
The next button field read came at 1988 ms. No receipt, no directory
change. Cheese read X after 14 ms and opened Catalogs. Both workers
joined.

Build 117 delivered two-poll taps with the same extended host deadline.
The first completed run presented both panes at presentation 468.
OunceShell read A after 2120 ms and displayed its virtual SD directory.
After the overlay moved focus, Cheese read X after 4 ms and opened
Catalogs. Both panes refreshed (4 and 16 readbacks). Both workers joined.
A separate longer-press run was interrupted after OunceShell opened the
directory. It provides no teardown evidence. The two-poll run preceded
the final exclusion of the empty texture upload from the frame counter.

The standalone repeat with that exclusion reached joint presentation 383.
OunceShell received a 34 ms A tap after 1976 ms. After focus changed,
Cheese received a 33 ms X tap after 10 ms. The virtual SD directory and
Catalogs appeared again. Both panes refreshed (4 and 15 readbacks) and
both workers joined. These observations use the extended host deadline.
The stock 30 s check still timed out on both panes.

Build 118 presented both guests at presentation 363 in the extended
host test. OunceShell read A after 1784 ms and opened the virtual SD
directory. After focus changed, Cheese read X after 8 ms and opened
Catalogs. These delays measure button reads. The next frame can arrive
much later. Both panes refreshed (4 and 17 readbacks), both workers
joined and both renderers closed. The ordinary 30 s run still timed out
on both panes. Four instrumented 30 s runs in 117/118/118/117 order
reached early CPU milestones sooner in both 118 runs, but none of
the four runs presented either guest within that deadline.

In the extended build 119 test, the first joint presentation was 396.
OunceShell read A after 2000 ms and showed its virtual SD directory.
Cheese read X after 4 ms and opened Catalogs. Both windows refreshed
(4 and 16 readbacks) and shut down cleanly. The standard run and all
four additional 30 s tests (118/119/119/118) timed out on both panes.
The instruction counts overlapped across builds. These runs do not
establish an improvement in time to first frame.

Build 120's first joint presentation was 390. Cheese received X in 10 ms
and opened Catalogs. OunceShell missed A. Its next button read was 2516 ms
after publication. Delivery had expired at 2501 ms. The directory did
not change. Both workers shut down after 4 and 36 readbacks.
In an isolated ARM64 test under QEMU, 100,000 checked fetches took
45.6–46.9 ms with the quantum reader and 81.7–115.5 ms before it.
Additional 30 s runs in 119/120/120/119 order missed both first frames.
The throughput samples overlap across versions under concurrent load.

The first extended build 121 run was interrupted. The same host binary
completed on repeat. First joint presentation 357. OunceShell received A
in 1941 ms and opened its virtual SD directory. After the overlay changed
focus, Cheese received X in 11 ms and opened Catalogs. Both refreshed
(4 and 15 readbacks) and shut down cleanly. The standard test timed out
on both first frames and released both instances. Slow guest frames over
2500 ms do not qualify for extended tap delivery. An interrupted repeat
of build 120 missed A with a 3483 ms frame and a 3006 ms delay until
the next read. The timing change in 121 does not cover that case.

In the extended build 122 test OunceShell received A after 1872 ms
and opened its virtual SD directory. Cheese received X after 14 ms
and opened Catalogs. Joint presentation 341, readbacks 4 and 14.
Both owners joined. Four additional tests (121/122/122/121) timed out
at the standard 30 s limit. The last main-thread instruction sample was
3.5% higher on average in Cheese and 6.6% higher in OunceShell on this
host. These samples include shutdown under varying concurrent loads.
They do not measure an improvement in first-frame latency.

The build 108 test used the unmodified KaiTube and Cemu binaries with
`--app-frames 3 --probe-dpad --app-seconds 1500`. First frames arrived
at 923 s and 1037 s under QEMU. Those are extended host checks. The
probe issued directional input, but image changes alone do not establish
input response. Build 108 had a fixed 30 s first-frame budget.

The build 112 repeat showed the KaiTube menu and a dialog in Cemu.
The supervisor stopped before the requested overlap count and shutdown
report. Treat these captures as partial evidence only.

The build 119 offscreen repeat with KaiTube and Cemu used the same
extended deadline. The first KaiTube frame at 446 s had a plain background.
A later frame showed Home. The Cemu frame at 517 s showed a dialog.
Each window changed at least twice after both appeared. The producer test
observed four D-pad state transitions and a neutral second controller.
Neither observation establishes application-level input handling.

In a separate build 120 offscreen test the producer waited for a new
KaiTube upload after both windows appeared. It sent Down, neutral, Up and
neutral after left uploads 1, 2, 4 and 5. Images 1, 2 and 5 showed Home,
Search and Home highlighted. Cemu received neutral input only. Both
workers joined. The first frames took 504 and 693 seconds under QEMU.
This checks the producer input path independently of launcher routing.

### Reading the console log

Run `python3 split-runtime/check-session.py /path/to/launcher-lifecycle.log`.
Keep the rotated `.previous` file alongside it if the run crossed rotation.
The report uses the Switch 2 tick rate from libounce. Times are relative to
the latest Split start, except for `startupMs` which measures the interval
from a pane's running marker to its first frame. If the launcher took a
frame before observing the running phase, the interval is unknown.
Exit 0 confirms two first frames, presentation, a later upload on both
sides and a clean return. Exit 1 indicates missing evidence or a failure.
Exit 2 indicates unreadable input or a session outside this test.


Build 106 reuses the build 105 engine. It adds two one-time markers to
`SD:/iz2s/launcher-lifecycle.log`. Start at the latest `split-begin`.
`split-runtime-started` means a guest is running, `split-first-frame`
means the launcher received its first frame and `split-nro-pair-live`
means the pair reached the display. Each `split-nro-refresh` records a
later successful upload for one pane (`panes=1` left, `panes=2` right)
while both were visible. Idle redraws never produce these markers.
A static application may update only on input. A fresh frame may contain
the same pixels. Check for two `split-closed` events and `split-return`
when diagnosing exit.

## External runtime sources

The portable runtime is maintained outside the launcher repository.
`display.patch` records the difference from the local pre-51 ns1-native tree.
`execution.patch` records the subsequent changes in 52.
`branches.patch` adds the register and control flow changes in 53.
`copies.patch` adds the packed pixel copy path in 54.
`faults.patch` fixes the store offset and pauses only the failing guest
in the paired desktop runner.
`windows.patch` adds bounded loop execution, per-pane display diagnostics
and a multi-frame desktop test in 56.
`gpu-memory.patch` adds per-guest address-space imports and independent
completion events for range registration and linear GPU mappings in 57.
`signals.patch` adds the Host1x counter queries in 58 and compiles the
Split-only read path in the portable memory manager.
`releases.patch` adds release processing, a two-guest status check and
a strict teardown test in build 59.
`queues.patch` adds the channel context and zero-loop changes in build 60.
`vectors.patch` adds byte inversion and reversal (MVN, RBIT) for both
vector lengths and conditional select instructions in build 61.
`fetch.patch` shares the checked page slice between the initial instruction
and its register-only continuation when the guest owns a quantum lease.
The initial read stays within a single 4 KiB page. If a wider fetch fails,
the decoder requests only the current instruction and drops the rest.
No snapshot survives a memory operation or a new dispatch. The short block
also handles BL, ADR, ADRP, MOVN and MOVK.
`staging.patch` coalesces short rows copied by two register pair loads
and two register pair stores in build 63. It checks the instruction
sequence and the runtime end pointers before reading the guest buffer.
Only non-overlapping, word-aligned spans of 16 to 32 bytes on linear pages
are eligible. Both register pairs are reconstructed before continuing.
Ordinary guest access checks and the interrupt path remain in effect.
`pools.patch` keeps 3D and compute class bindings across submissions on
the same virtual queue. Descriptor table addresses and invalidation
generations are staged and checked per channel. No host addresses are
saved. This handles setup only. Shader execution is still incomplete.
`sha2.patch` routes the four ARMv8 SHA-256 instructions through the
existing VIXL simulator. Both libounce fixtures now verify a known digest
before opening their VI2 windows.
`copy-engine.patch` stages contiguous pitched copies in guest memory.
It checks each mapping and limits ordinary snapshots to 16 MiB.
Depth/stencil staging can use one extra MiB (17 MiB combined per
submission). This fits two 1920x1080 four-byte buffers with 1152 padded
rows each. Repeated operations on the same surface reuse its snapshot.
Aliasing color and depth writes to one snapshot is rejected.
Overlapping buffers, read dependencies on uncommitted writes, tiled
layouts and unknown flags are rejected by this linear path.
It also enables VIXL integer min/max and signed widening reductions.
`row-call.patch` also recognizes the complete size-checked row copy
including its ordinary return. W-index address arithmetic stays in the
checked register block. Special return forms retain the general decoder.
`compare.patch` implements packed S/D floating comparisons through
the existing floating-point backend, including unordered operands,
absolute comparisons, aliased operands and zero comparisons.
`load.patch` handles ordinary aligned LDR and LDUR reads directly through
the same coherent guest accessor as VIXL. A data read ends the dispatch.
It also supports SXTW and SUBS immediate in register-only blocks.
`vectors-fp.patch` adds packed FMLA/FMLS, indexed multiply and fused
operations, FABS, FNEG and FSQRT. Each destination is written once
after all inputs have been consumed, including aliased broadcasts.
`targets.patch` stores the guest color attachments, surface clip,
shading rate surface and clear parameters per channel. Clear and draw
commands require separate execution support and are never silently ignored.
`tiled.patch` adds 2D uploads to single-layer Turing Color2D surfaces.
The decoder supports byte widths and identity remapping. It preserves
padding and earlier partial uploads to the same destination, and caps
source and destination staging at 16 MiB in total per submission.
It also handles bounded macro loops, masked updates, comparisons and
root table writes. Indexed integer MUL, MLA and MLS use the VIXL
SIMD decoder for halfword and word lanes.
`clear.patch` adds clipping and staged, single-layer RGBA and BGRA
UNORM clears for linear and Turing 2D targets. It records vertex, blend
and viewport parameters independently for each guest. Unsupported draws
reject the submission, including any pending clear and completion writes.
`trailing-read.patch` lets a register-only block finish with a single
checked scalar load. An interrupt or a page boundary ends the block.
The program counter advances past the read only if it completes.
`shift-insert.patch` uses the scalar and vector VIXL decoders for
SLI, SRI and right-shift accumulation. The libounce programs cover
aliased inputs, unsigned rounding, 64-bit shifts and upper lane clearing.
`triangles.patch` adds a CPU rasterizer for single-instance triangle
lists. It reads static FP32 attributes and bounded straight-line vertex
and constant-color pixel programs. Only unblended single-target RGBA8
and BGRA8 were covered in this initial patch. Later patches add sampling,
limited branches, blending and stencil support. A draw outside this subset rejects the batch.
`uniforms.patch` interprets byte offsets in 256-byte hardware root
tables, tracks constant buffer bindings and resolves supported FP32
constants at draw time. Vertex streams can include normalized RGBA8.
Commands read prior uploads in order, and repeated draws on one
attachment share the private staging copy.
`negated-product.patch` adds scalar FNMUL using the existing guest FP
rounding and exception handling before sign inversion. The VI2 fixture
checks the single precision register tuple, double precision aliasing,
signed zero and clearing of upper lanes.
`interpolation.patch` adds center-sampled inputs for 2D draws with
unit clip W, scalar reciprocal, finite half pairs and straight-alpha
source-over. It also supports explicit unconditional render mode with
no override. Texture reads and perspective transforms remain unsupported.
`sampling.patch` reads one bound, normalized blocklinear 2D texture
per supported fragment program. Point and bilinear sampling use a
draw-local cache. Constant UVs and colors allow one evaluation per
triangle. This is a bounded subset for UI draws. It does not add
general Vulkan support or change the advertised device profile.
For Split workers only, terminal data faults also suspend the failed
thread. This avoids spinning at the same guest instruction while closing.
`streaming.patch` sends tiled uploads through a reusable 4 KiB buffer.
Source traffic and ordinary staging each have a 16 MiB cap per batch.
Reusing a staged target does not reserve a second copy. A read failure
in the last texture still aborts the whole batch before any write.
`shader-barrier.patch` accepts shader cache invalidation in both the
3D and compute streams. The interpreter is synchronous, and its caches
are local to a draw. Unknown flags still reject the submission.
`line-state.patch` validates line stipple state during normal driver resets.
Triangle draws are unaffected. Actual line primitives remain unsupported.
`bus.patch` scopes the CPU bus lock to the guest memory owner. Cores
within one guest still serialize their accesses. Distinct guest memories
no longer share that lock. Mapping checks and reservation coherence remain
inside every read and write.
`present.patch` resolves a VI2 producer dependency through the presenting
guest’s active graphics channel or CPU display timeline. The two timelines
are distinct. Unknown and incomplete GPU producers never authorize a read.
`aperture.patch` gives GSV its 40-bit virtual aperture. An imported VM
retains its negotiated upper bound. Each active range owns a separate
private small-page slot, mapped only for the actual bytes registered.
Signal pages stay reserved and the 128-range limit remains in force.
`c797.patch` binds the extended guest graphics query to the CPU renderer
per control descriptor. Legacy queries retain the Maxwell profile.
The two supported subchannels can invalidate draw-local texture data.
No 2D or inline engines are enabled. Unknown commands still fail.
`submit.patch` supplies the address-space import revision separately from
the channel version. The queue validates the total across all entries
before allocating up to 64 KiB. Existing staging and draw limits remain.
Do not use build 87. It lacked the address-space revision.
`registrations.patch` shares a single per-guest capacity between memory
registrations, range handles and mapping slots. Handle zero stays reserved.
The surface and client budgets remain independent.

`graphics-pass.patch` handles the SET_ZT_A packet that stopped the
build 129 Switchfin test. The software renderer stages single-layer
depth and stencil clears. D16, D24 with either stencil order, D24X8,
S8, D32f and D32f with stencil are supported. One virtual tile layout
is used internally. No hardware depth layout or raw depth export has
been validated. Clear rectangles share the submission work limit.
Compressed, sparse, multisampled and layered clears remain unsupported.
Depth and stencil tests during draws are separate from attachment clears.

`stencil.patch` adds per-face stencil tests to the existing UI triangle
path. The face is chosen before winding normalization. Discarded
fragments never update either buffer. The renderer checks the selected
attachment, compare and write masks, and charges each sample against
the common work limit. A selected depth attachment with both tests off
is idle. Active depth tests, depth writes and multisampling remain
unsupported. These tests do not exercise general game rendering.

`surface-ranges.patch` lets a single color or depth attachment span
adjacent guest mappings. Every piece resolves independently, with one
copy per surface and one pending write per piece. A second clear or
draw can reuse that copy only when all backing slices match in order.
Holes, overlapping backing, partial reuse and exhausted write slots fail
before publication. The submission still allows 64 pending operations.
DMA and command reads keep their single-range requirements.

The regression builds two 1920x1080 views from six independent 4 MiB
blocks. Both views are cleared twice. It checks every output pixel,
all padding rows, the first byte beyond each view and the final release.
It also checks that missing tails, aliased backing and a failed final read
publish no data. A failure during final writeback cannot be rolled back.

`descriptor-fifo.patch` adds two- and three-word constant buffer
descriptor reads in the virtual TU104 macro interpreter. Each macro
must supply an aligned address and a supported count before the load
barrier. The barrier drains the parameters and resolves each word using
the same checked read and pending-write overlay as the shader. No data
persists between macro invocations. No general DMA writes are supported.

`views.patch` supports uncompressed GSV views. In the build 127 offline
Switchfin run, the worker rejected three kind 3 aliases of existing 4 MiB
ranges before the program stopped in descriptor pool cleanup. The prior
worker only accepted kind 6. In the guest OunceVK driver, kinds 1 to 5
represent depth/stencil surfaces and kind 6 is an ordinary view.

Worker 211 checks matching uncompressed kinds and returns the selected
kind. The mapping still needs valid backing from the same guest, a live
client, free virtual space and an available slot. Worker 212 can change
an aligned subset of a single mapping. Uniform views use one tag. Mixed
views allocate one byte per 4 KiB page. Worker 213 removes one complete
mapping. Other aliases remain valid and keep the backing registered.
The CPU copy engine addresses backing bytes directly. The views patch
only covers registration and lifetime. See the clear and stencil tests
above for the supported rendering operations.

`raster.patch` tests front and back faces in window coordinates before
normalizing triangle orientation. It also supports register swizzles,
sign changes, saturation and denormal handling for finite packed halves.
`primitive.patch` supports strips and fans for non-indexed UI geometry. Macro
execution has a per-submission cap of 2048 steps plus four per input word.
`recycle.patch` assigns VI2 its own WSI release ID. A guest GPU acquire can
observe a completed copy in the same VM until that sync session closes.
`spans.patch` clips fixed-point triangle spans at sample centers. Each batch
allows 16 Mi work units shared across scanlines, samples, shaders and texel reads.
`blend.patch` supports source and destination color and alpha factors with
an additive equation. Unsupported equations still reject the batch.
`fragments.patch` allows FADD with a third-source constant and a zero register.
The per-batch allowance now covers 1920 × 1080 × 32 work units. Guest shutdown
cancels pending drawings before pause, including within a large triangle.
`controller.patch` builds a Split-only NPad service. Device changes wait
for an active per-user controller record and its assigned shared memory.
The patch also begins draw cancellation before the native worker pauses.
`bindings.patch` binds touch and gamepad devices once before running
each pane. The Split service no longer reloads another pane's devices.
The live test checks both D-pads and closing the first input owner.
`discard.patch` handles finite FP32 predicate comparisons, min and max,
uniform reciprocal and conditional fragment discard. The work ceiling is
1920 × 1080 × 80 units per submission with per-row cancellation.
`bursts.patch` handles packed pixel copies, fills and in-place conversions
in groups of up to 64 samples. A row exit retires its comparison and
final branch only after the pending write succeeds. Each group is bounded
to the current pages and at most 1,536 instructions. The offscreen host test
accepts an optional `--probe-dpad` with `--app-frames 2` or higher. After
both panes display a frame it presses and releases Right then Left on the
first virtual pad and checks the second remains neutral. Delivery to HID
does not establish that an application reacted to these events.
`shader-flow.patch` supports bounded forward branches in the fragment stage,
signed float conversion, square root and uniform integer compares for
scalar inputs. Programs have a 256-instruction ceiling. Straight-line
exports collapse trailing register copies after resolving their order.
The per-submission limit is 1920 × 1080 × 160 units including overdraw.
`sample-paths.patch` evaluates two predicate tables and register selects.
A draw can use up to eight texture instructions. Only executed branches
access descriptors. An invalid active sample cancels the submission.
`page-stores.patch` reuses the checked instruction window for short loops.
Page initialization covers at most 64 cache lines or 64 fill words and
renews the coherence lease after crossing a batch boundary. A final scalar
store can end a register block using the ordinary guest memory writer.
`saturation.patch` clamps FP32 add, multiply and fused operations when
requested by the shader. Fragment programs can load immediate values into
uniform registers, copy them or broadcast them to ordinary registers.
`write-mask.patch` preserves disabled color components for RGBA and BGRA
targets. The per-draw vertex limit is 12,288. Buffer limits, work budgets
and cancellation at triangle and scanline boundaries still apply.
`block-costs.patch` charges the actual shader path through the next control
instruction. Skipped branches and discarded fragments never spend credits
on unexecuted blocks. The total work ceiling is unchanged.
Packed single and double conversions in `convert-lanes.patch` keep the source
intact through both operations, including in-place widening in KaiTube.
Both test guests check low and high halves and signed zero.
`lookup.patch` recognizes one match-finder loop. Each read checks guest
access. A partial iteration resumes at CMP after a completed index read.
The fast path cannot cross a 64-instruction quantum or a code page.
`lookup-tail.patch` also checks the optional twelve-instruction suffix
that compares three more bytes. A shorter budget or a changed instruction
leaves that suffix to the ordinary decoder. The tests compare registers,
flags and resume locations at each exit, including a failed second read.
`guard.patch` keeps nested reads and writes inside a live CPU grant for
the same thread and domain. Each access still checks the gate, resolves
its own mapping and permissions and uses coherent storage. No guest page
or address is cached. Standalone builds keep ordinary admission.
`read-groups.patch` groups ordinary scalar reads with bounded register
operations. Each data read discards its instruction window. Every new
access checks the gate, mapping and permissions. The transaction ends
at a page boundary, interrupt, failed read or after 32 accesses at most.
`rgb.patch` recognizes two packed color operations inside a verified pixel burst.
It checks register dependencies and computes the same intermediate results
with unsigned arithmetic. Unsupported encodings use the scalar evaluator.
Memory access, cancellation, loop exits and commit logic are unchanged.
`offset-pairs.patch` handles ordinary W/X offset pairs and aligned scalar
stack accesses. Each pair still performs two checked accesses in order.
Loads update registers only after both succeed. Stores retain the first
write on a fault in the second. Misaligned SP, page crossings, SIMD pairs
and writeback forms stay with the normal decoder.
`interrupt.patch` gives each running system its own nonblocking interrupt
pipe. A socket wait borrows the pipe from the system that submitted it.
Cancellation wakes only that system's waits. The owner drains its own
notifications after service shutdown and closes its pipe on destruction.
The Split overlay builds the system object, BSD service and socket library
together from pinned sources. Other profiles retain their original code.

`socket-errors.patch` builds a separate copy of the socket translator
for Split. An offline media test previously received invalid argument
(22) for an unreachable network. The guest BSD service now reports
network down (100), network unreachable (101), host unreachable (113)
and message too long (90) before the NRO's own libc conversion.
The regression compiles the same patched source and exercises all 18
network result types. It leaves host connectivity unchanged.

`input-receipts.patch` tracks successful virtual FullKey and SystemExt
button reads per application. A lone face or D-pad press remains visible
until the guest reads it or 250 ms have elapsed after release. Starting
another action, changing focus, entering HOME, or opening the overlay
discards pending input. The launcher tags routing changes in the high
attribute bits of the private controller sample. Inactive panes get no
buttons. Reads of timestamps, sticks and other memory never acknowledge
a press. This mechanism does not change the virtual controller layout,
physical input bindings, access checks or normal single-app handoff.

`dispatch.patch` scopes a memory owner and its nested CPU grant to the
current interpreter quantum. A guest access still checks retirement, the
gate, the live mapping, permissions and the coherent storage operation.
No host page or translated guest address is cached. Cross-page operations
retain full validation, including all pages of a write before its first
byte changes. Switching threads, replacing the memory binding or leaving
the scope disables reuse. The grant is released when scheduling yields.

The register interpreter also handles replicated logical immediates, bit
and byte reversal, leading zeros, variable logical shifts, shifted add and
subtract, and logical flag updates. Reserved forms fall back to the ordinary
decoder. These forms occur during relocation and string comparison.
The AArch64 differential test covers both operand widths and all sixteen
starting flag combinations. The logical mask check enumerates all 16,384
width, N, rotation and run-length combinations.

`pixel-rows.patch` handles the first pixel before a paired copy loop
when its load, store, comparison and optional alpha operation match the
rest of the loop. The short word-fill path repeats every original source
read and submits one checked write of up to 16 words. Both paths verify
the instruction sequence in the current fetch window. Unexpected strides,
insufficient budget, cancellation or a denied access return control to
the ordinary decoder without committing a partial batch.

`pad-frame.patch` changes the short press expiration rule for a slow pane.
The launcher advances a per-pane counter only after presenting a new
upload. A redraw of the overlay and a new upload from the opposite pane
leave it unchanged. The input mailbox size and unmodified NROs stay the same.

A single face button or D-pad pulse normally expires 250 ms after release.
After two consecutive uploads between 250 and 2500 ms apart, a press
during the next estimated frame can survive until the previous frame
period plus 250 ms, capped at 2500 ms from release. This is an
extension of the ordinary deadline. The first receipt clears the pending
pulse. A new frame, touch or stick deflection removes the extension.
Changing focus, opening the overlay or a new button combination cancels
the pulse. Missing or stalled frames do not accumulate input.

`tap-grace.patch` separates the ceiling on the previous frame period
from the maximum age of a released tap. Previously a 2473 ms frame had
only 27 ms of margin. One OunceShell read arrived 2516 ms after press
and 2481 ms after release. It missed the old deadline by 15 ms.
The timing regression covers counter wrap, a single receipt through
either NPad field and cancellation during the added margin. No queue
or delayed action survives a change of focus.

Build 123 reached AESE in Switchfin, which the Split decoder did not
recognize. `vector-rounds.patch` routes AESE, AESD, AESMC and AESIMC to
the existing VIXL simulator. The guest does not need host CPU extensions.
The two VI2 fixtures check a standard zero-block AES-128 known answer
through libounce and verify scalar and packed half conversions before
drawing. A missing operation prevents the fixture from displaying.

Build 122 stopped KaiRadio at FCVT S0,H0 before its first frame.
`half-conversion.patch` handles the four scalar H/S and H/D conversions
and the four packed FCVTL, FCVTL2, FCVTN and FCVTN2 forms for H/S.
It uses fixed ARMv8-A instructions with the pane's FPCR and sticky FPSR,
restores the host state, and preserves the low half of FCVTN2 even when
the operands alias. This does not enable FP16 arithmetic. The ARM64 test
requires the local hblauncher musl compiler and QEMU. It compares every
binary16 value with an integer reference and tests direct D-to-H rounding.

`scalar-tail.patch` lets an ordinary byte, halfword, word or doubleword
store finish a register or read group. Register offsets share the load
decoder. The interpreter releases the read lock before performing one
checked write and commits the preceding instructions before reporting a
store fault. The next dispatch always fetches fresh code. Scaled word
fill loops retain priority. A read group can also advance a single
non-aliased general-purpose register before or after an integer load.
The register is only committed after a successful read. Stack writeback,
unaligned addresses, signed loads and pairs stay on their existing paths.

`indexed.patch` covers integer pre-index and post-index memory accesses,
including stack frame pairs, and immediate ADD/SUB using SP. Each memory
operation goes through the guest accessors in program order. Loads stage
both values before updating registers. If the second store fails, the
first stays committed and the base is unchanged. Aliasing writeback,
unaligned SP or data, and pairs spanning pages use the regular decoder.
The read-only instruction group borrows the current quantum's existing
memory owner when it matches. Each read still validates the active grant,
binding, mapping, permission and coherent storage operation. The group
cannot continue under a different nested window.

`call-frame.patch` groups contiguous X29/X30 and X19–X28 saves and
restores on a 16-byte aligned stack. One checked transfer covers only
the consecutive register slots in the current data page. The instruction
window, frame allocation and scheduler budget bound the group. Unrecognized
orders and gaps stop grouping. A failed grouped transfer leaves SP and all
registers untouched for the ordinary per-operand handler. RET after a
restore always gets a fresh fetch.

The same patch recognizes a register-only address calculation for four-byte
pixels in 16 by 128 tiles. All 19 instructions including RET must match
within the current execute window. The calculation preserves the 32-bit
wraps, temporary registers, flags and link address. The test compares the
result with scalar interpretation and, on AArch64, independent inline
assembly. No guest address, NRO name or rendering resolution is assumed.

`window-grant.patch` acquires a single counted CPU reader per quantum.
Admission and the check for waiting graphics writers happen under one lock.
Nested callers reuse a live reader only for the same owner. Publication
callbacks can finish even when another writer queues. An active reader
keeps the writer out. Atomic state checks on each transfer still reject
failed publication and retirement. Registry lookups take only the domain
and binding identity, leaving the original resolver in place. Each access
still resolves the current mapping, checks its permission and performs a
coherent storage operation. No translation, guest bytes or permission
is retained. The host tests queue two graphics writers and check nested
ownership, publication, shutdown and a failing callback.

Apply the patches in order, skipping versions already applied to the runtime.
The development runtime already contains all seventy-six. The host-only
overlay, `live-input.patch`, binds the pad mailbox and touch source to each
NRO on its owner thread. It follows the console worker's initialization
and shutdown order. Earlier live host probes could observe launcher button
routing but did not deliver these buttons to the guest HID device. The
separate offscreen driver has its own input bindings.

```sh
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/display.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/execution.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/branches.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/copies.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/faults.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/windows.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/gpu-memory.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/signals.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/releases.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/queues.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/vectors.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/fetch.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/staging.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/pools.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/sha2.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/copy-engine.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/row-call.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/compare.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/load.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/vectors-fp.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/targets.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/tiled.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/clear.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/trailing-read.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/shift-insert.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/triangles.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/uniforms.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/negated-product.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/interpolation.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/sampling.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/streaming.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/shader-barrier.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/line-state.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/bus.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/present.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/aperture.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/c797.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/submit.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/registrations.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/raster.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/primitive.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/recycle.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/spans.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/blend.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/fragments.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/controller.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/bindings.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/discard.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/bursts.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/shader-flow.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/sample-paths.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/page-stores.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/saturation.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/write-mask.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/block-costs.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/convert-lanes.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/lookup.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/guard.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/read-groups.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/live-input.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/rgb.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/offset-pairs.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/interrupt.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/input-receipts.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/dispatch.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/pixel-rows.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/pad-frame.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/indexed.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/call-frame.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/window-grant.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/tap-grace.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/scalar-tail.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/half-conversion.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/vector-rounds.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/startup-progress.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/writer-progress.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/socket-errors.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/views.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/lookup-tail.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/graphics-pass.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/stencil.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/surface-ranges.patch
patch --batch --forward --fuzz=0 -d "$NS1_NATIVE" -p1 < split-runtime/descriptor-fifo.patch
```

Building requires the matching SDK, portable core libraries, object archives,
reports and compiler environment. Use a fresh label and the original portable
libraries report. Start in the console-menu directory.

```sh
launcher="$PWD"
cd "$NS1_NATIVE"
label=split133-rebuild
python3 -B "$launcher/split-runtime/rebuild-cpu.py" "$label" \
  --libraries build/native-portable-iz2s-51/report.json
python3 -B tools/build-native-runtime.py --label "$label"
python3 -B tools/build-native-game-entry.py --label "$label" \
  --libraries "build/native-portable-$label/report.json" \
  --runtime-report "build/native-runtime-$label/report.json" --split-runtime
python3 -B tools/package-native-image.py --label "$label" \
  --build-report "build/native-game-$label/report.json"
```

The two legacy modules share a shutdown receipt layout. Build 113 moves all
three receipt fields by 64 bytes. Each pane retains the verified image size
and uses the matching layout through join, even after the launcher frees the
snapshot. Both layouts are covered by the receipt test. A different
image requires a fresh review of the offsets and the image size and digest in
`native-build/native/split-engine-manifest.h`. The packager rejects unknown
images. Ordinary launcher updates omit the experimental runtime by default.

## Local checks
Run the nested CPU grant test from the runtime root with
`python3 -B "$launcher/native-build/status/tests/check-grant.py" build/native-portable-iz2s-51/report.json`.
It uses the actual AArch64 gate implementation and separate thread and domain identities.

From console-menu, set `IZ_LAUNCHER` to the SDK source/izlauncher directory
and `NS1_NATIVE` to the patched runtime root. The following commands use the
verified local test image and a new destination ZIP.

```sh
export IZ_LAUNCHER NS1_NATIVE
image="$NS1_NATIVE/build/native-image-iz2s070r/engine.izdata"
bash native-build/status/tests/check-split.sh "$image"
python3 -B build-update.py /tmp/IZ2S-launcher-0.7.0.zip --split-runtime "$image"
```

The host checks cover placement and lifecycle faults, composition and input.
The SDK placement test uses simulated reservations. It does not execute the
module on a console. For application tests use the paired NRO runner in
`tools/check-nro-split-local.py` in ns1-native. Require nonzero readbacks
from **both** windows, continued operation, normal shutdown and joins.
A clean process exit alone is insufficient.

### Sustained presentation

Start in the portable runtime directory. Pass a fresh label for each run.

```sh
python3 -B tools/check-nro-split-local.py --build-report "$HOST_REPORT" \
  --label pair133 --quantum-lease --app-pair "$LEFT" "$RIGHT" \
  --app-seconds 900 --app-frames 3
```

For animated applications, check the completed host report against both
original NROs, in launch order, with Python 3.11 or later.

```sh
python3 "$launcher/split-runtime/verify-pair.py" build/local-game-run-pair133 "$LEFT" "$RIGHT"
```

The verifier requires each image to change at least once while both
panes are presenting, plus two clean joins. A static menu may be working
even when the test cannot prove an image change. The test does not
establish input handling, console performance or general compatibility.

`--app-frames N` requires each pane to produce at least N-1 additional
frames after both first frames have arrived. Check `frameTargetReached`
alongside `bothRunning`. The host records changes in pixel data separately.
The desktop runner atomically replaces `frames.partial.json` at early
frames and then at increasing intervals. It preserves the most recent
checkpoint on interruption. Only `result.json` can confirm shutdown.
Static images can have successful redraws without changes. A redraw alone
is insufficient evidence for input or interactive performance. The
console deadline is independent of these options.

Build two changing VI2 fixtures using the local libounce SDK. Each NRO
writes a distinct counter to the first samples after the previous release.
Use them as LEFT and RIGHT above. Require positive `changedFrames` for
both panes. For a static control use the unmodified pre-56 fixtures.

```sh
for side in 1 2; do
  "$DEVKITPRO/devkitA64/bin/aarch64-none-elf-gcc" \
    -specs="$DEVKITPRO/libounce/switch.specs" -D__SWITCH__ -D__SWITCH2__ \
    -DSIDE="$side" -march=armv8-a+crc+crypto -mtp=soft -fPIE -O2 \
    -I"$DEVKITPRO/libounce/include" tests/split-vi2.c \
    -L"$DEVKITPRO/libounce/lib" -lounce -o "pane$side.elf"
  "$DEVKITPRO/tools/bin/elf2nro" "pane$side.elf" "pane$side.nro"
done
```

### Regression test for a failed guest

Run this negative test only under the Linux guest harness. Build a
temporary copy of the left VI2 fixture with a single unmapped load at
the start of main. The standard checker must reject the pair. The
isolation check requires exactly one recorded guest fault, at least two
frames in the other pane and a normal join of both core owners.

```sh
work=$(mktemp -d)
sed '/^int main(void) {/a\    __asm__ volatile("mov x0, xzr\\nldr x0, [x0]" ::: "memory", "x0"); return 1;' \
  tests/split-vi2.c > "$work/fault.c"
"$DEVKITPRO/devkitA64/bin/aarch64-none-elf-gcc" \
  -specs="$DEVKITPRO/libounce/switch.specs" -D__SWITCH__ -D__SWITCH2__ -DSIDE=1 \
  -march=armv8-a+crc+crypto -mtp=soft -fPIE -O2 -I"$DEVKITPRO/libounce/include" \
  "$work/fault.c" -L"$DEVKITPRO/libounce/lib" -lounce -o "$work/fault.elf"
"$DEVKITPRO/tools/bin/elf2nro" "$work/fault.elf" "$work/fault.nro"
label="fault133-$$"
if python3 -B tools/check-nro-split-local.py --build-report "$HOST_REPORT" \
  --label "$label" --quantum-lease --app-pair "$work/fault.nro" pane2.nro \
  --app-seconds 30 --app-frames 2
then
  echo "Unexpected successful pair" >&2
  exit 1
fi
python3 "$launcher/split-runtime/verify-isolation.py" "build/local-game-run-$label"
```

### Controller and menu regression

Use the unmodified Cheese 0.9.6 and OunceShell binaries in that order.
The host probe sends A and X through the normal launcher input path after
the pair appears. It captures 320 by 180 BGRA images before and after
each tap. Run from the portable workspace, with the console-menu path in
`launcher` and the original NRO paths in `LEFT` and `RIGHT`.

```sh
label="focus133-$$"
probe="build/$label"
python3 -B "$launcher/split-runtime/prepare-focus.py" "$launcher/native-build" "$probe"
python3 -B tools/check-nro-split-local.py --build-report "$HOST_REPORT" \
  --label "$label" --quantum-lease --app-pair "$LEFT" "$RIGHT" --live-launcher "$probe"
run="build/local-game-run-$label"
python3 -B "$launcher/split-runtime/verify-live.py" "$run" "$LEFT" "$RIGHT"
python3 -B "$launcher/split-runtime/check-controller.py" "$run" --focus-pair --check-response
```

The helper works on a private copy. It leaves the launcher's per-pane
startup settings intact. The first check requires both panes to present,
refresh during overlap, and close. The second requires separate guest
receipts and changes away from the clock in both images. Inspect the
captures for the SD directory on the right and Catalogs on the left.
A redraw alone does not establish that the intended view opened.

### Live launcher control

To exercise the launcher session loop, use a copy of its `native-build`
directory under the portable workspace. This run keeps the console deadlines
and uses the real offscreen guest renderers. Launcher-side Vulkan calls are
simulated in this test. The live provider joins each naturally finished
application and returns its exit status. A clean exit before the first
frame still fails the pair test.

```sh
python3 -B tools/check-nro-split-local.py --build-report "$HOST_REPORT" \
  --label live133 --quantum-lease --app-pair pane1.nro pane2.nro \
  --live-launcher "$LAUNCHER_NATIVE_BUILD" --require-vi2-teardown
python3 "$launcher/split-runtime/verify-live.py" build/local-game-run-live133 pane1.nro pane2.nro --fixtures
```

The controller test builds two isolated libounce NROs and a temporary
launcher test harness. Set `DEVKITPRO`, `NS1_NATIVE` and `HOST_REPORT`
to the toolchain, runtime root and local host build report. Run from
the console-menu directory.

```sh
bash split-runtime/test-taps.sh
```

The fixtures poll every other guest frame. The harness sends three
two-poll A presses to the right pane, changes focus through the overlay
and sends three two-poll X presses to the left. The verifier requires
one guest summary per pane, three press and release edges per summary,
no unexpected button downs, paired presentation, the stock deadline
and both teardown receipts. Six runs of build 114 recorded 36 presses
and 36 releases. In 31 cases the virtual pad field was first read after
release. This measures input delivery to the fixtures only.

To exercise the slower pane, run the same harness with a different schedule.

```sh
bash split-runtime/test-taps.sh --slow-right
```

The right guest sleeps for 400 ms after each of its first nine uploads.
The left guest keeps its normal cadence. Two-poll A taps follow the third,
fifth and seventh right uploads. The overlay selects the left pane after
the ninth. Each guest must report three presses and releases and zero
unintended button downs. All three right receipts must come after release
and at least 300 ms after publication. Window IDs and field reads alone
are insufficient for this check.

In a host build with display tracing enabled, the controller diagnostic
reports publication, the previous and next reads of a recent button field
and any confirmed receipt. All times are relative to publication in ms.
A read of an older slot is not a receipt for the current press. A receipt
does not prove that the application acted on the press. For that, check
the guest's own summary or compare the recorded frames.

```sh
python3 split-runtime/check-controller.py "$NS1_NATIVE/build/local-game-run-$label"
```

For the A then X focus diagnostic, add `--focus-pair`. This requires
exactly one receipt per guest in the expected button order. Check the
recorded frames separately for the intended application response.

For the live pair test, inspect `runtime/launcher-pair.json` together with
`runtime/result.json`. A nonzero `jointPresentation` is the first successful
presentation containing both application frames. Separate readbacks alone
fail the harness. A later `refreshMask` bit records an additional submission
from the left (1) or right (2) pane, including static content. It does not
measure a visual change. The standard report records a 30 s base interval and a 300 s cap. The host focus regression checks both switches, neutral
input for the inactive NRO and suppression of overlay controls on close.

Use `--require-vi2-teardown` only with these fixtures. Both must reach
their final diagnostic after releasing their resources. A missing receipt
or a VI2 check failure fails the run even if the application returns
through a startup stub that discards its exit code. See `fixture-status.json`.

Each pane in `first-frame.json` records the first CPU stop, rejected write
category (null, low page, other), and distinct graphics requests grouped by
service when available. Requests do not establish success. Only events with
a matching host core identity are attributed to a pane. Shared emulator
warnings remain at session level. Host tracing is excluded from the SD runtime.

The host tests use QEMU. To verify the fast path against ordinary
AArch64 instructions, build `split-branch.cpp`, `split-scalar.cpp` and `split-copy.cpp`
using the AArch64 musl toolchain with C++20, static linking and the runtime
`source/cpu` directory on the include path. Keep assertions enabled.

## Replay a pair of application captures

Use the first images written by a single paired run. Keep the two inputs
in application order. The desktop compositor test validates visible flat
areas of each capture through 48 Vulkan frames, including pane swaps and
picture in picture. It checks input placement and channel order. It cannot
establish that an application renders a second frame or accepts input.

```sh
run="$NS1_NATIVE/build/local-game-run-iz56-interactive/runtime"
t=native-build/status/tests
cc -std=gnu11 -O2 -I"$IZ_LAUNCHER/../../sdk/sb4/include" \
   "$t/split-compositor.c" -o /tmp/iz56-compositor -lm -lvulkan
for side in left right; do
    magick "$run/$side.png" -depth 8 "bgra:/tmp/iz56-$side.bgra"
done
/tmp/iz56-compositor --capture /tmp/iz56-left.bgra /tmp/iz56-right.bgra /tmp/iz56-view.ppm
```
