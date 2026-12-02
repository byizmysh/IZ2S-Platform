# attach

kaiHEN's attach module, `build/subsdk`. The release installs it as
`sdmc:/kaihen/bin/attach/subsdk`, and LayeredFS adds it to the code of every
64-bit Switch 2 game as one more `subsdk` while `[modules] attach` is on
(`../hen/README.md`). It is off by default: it changes every game's code, and
only a plugin that reaches the running game, such as a cheat engine, needs
it.

rtld runs the module's initializer before the game's `main`. It opens
`ldr:ro` and sends `KaihenRoCommand_AttachProcess` with the game's process
handle. RO holds the handle while the session is open, which is for as long
as the game runs, so plugins find the game through `ro:dmnt`'s
`GetApplicationProcess` (`../libkaihen/PLUGINS.md`). The session is not the
game's NRO context, so the game can still use `nn::ro`.

A process can hold one connection to the `sm:` port at a time, and the
game's SDK already holds it. The module therefore gets `ldr:ro` through the
SDK's own `nn::sm::Initialize`, `nn::sm::GetServiceHandle` and
`nn::sm::Finalize`, which rtld binds when it relocates the module. They are
weak imports: a game whose SDK lacks them starts without the module's work.

On Switch 2, Loader loads `subsdk0`, `subsdk1` and so on up to the first
missing one, so LayeredFS puts the module in the next free slot.

The module is linked as a shared object without startup files
(`attach.ld`, `source/crt0.s`): MOD0 at the start, `kaihenAttachInit` as its
`DT_INIT`, and no symbols of its own visible to the game.
