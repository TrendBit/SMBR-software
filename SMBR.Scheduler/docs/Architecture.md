# SMBR.Scheduler — Architecture

This document describes how the SMBR.Scheduler library is built and how it works internally.
For the scripting language itself (syntax, commands, examples) see [README.md](../README.md).
For C++/REST integration, builds, tests, and documentation generation, see
[Development.md](Development.md).

## Purpose

SMBR.Scheduler executes user-defined scripts ("recipes") on the SMBR device. A script is a
sequence of device commands (illumination, heating, mixing, pumping, measurement, ...) with
basic control flow. The library provides:

- script upload (from string or file),
- asynchronous execution with start/stop control,
- runtime status reporting (output, current execution position, finish message),
- recipe persistence to disk.

## Component overview

| Component | File(s) | Responsibility |
|-----------|---------|----------------|
| `Parser` | [Parser.cpp](../src/Parser.cpp) | Converts plain text into a `Script` / `Block` tree. |
| `Script` / `ScriptLine` / `Block` | [Script.hpp](../include/SMBR/Script.hpp), [Script.cpp](../src/Script.cpp) | Parsed representation: blocks with lines, tokens, argument accessors. |
| `Interpreter` / `CommandFactory` / `ICommand` | [Interpreter.hpp](../include/SMBR/Interpreter.hpp), [Interpreter.cpp](../src/Interpreter.cpp) | Builds an executable command tree from blocks; central command registry. |
| Basic commands | [BasicCommands.cpp](../src/BasicCommands.cpp) | `loop`, `wait`, `print`, `event`, nested/named block commands. |
| Module commands | [ModuleCommands.cpp](../src/ModuleCommands.cpp), [ModuleCommands.hpp](../src/ModuleCommands.hpp) | Device commands mapped onto `ISystemModule` calls. |
| `Scheduler` | [Scheduler.hpp](../include/SMBR/Scheduler.hpp), [Scheduler.cpp](../src/Scheduler.cpp) | Orchestration: upload, start/stop, background execution thread, runtime info. |
| `Recipes` | [Recipes.hpp](../include/SMBR/Recipes.hpp), [Recipes.cpp](../src/Recipes.cpp) | CRUD operations for recipe files on disk. |
| `Stack` | [Interpreter.hpp](../include/SMBR/Interpreter.hpp) | Publishes the current execution position (line numbers) for UI reporting. |

## Execution pipeline

```text
setScriptFromString/File -> Parser -> Script (blocks + defaults)
                                  -> validate commands with defaults

start(variables) -> merge defaults + overrides -> build and validate ICommand tree
                                              -> pending execution (values + tree)
                                              -> background thread -> run(rctx)

RuntimeInfo <- effective values, stack updates, output, finish status
```

1. **Parse.** `Parser::parseContent()` / `parseFile()` read the script line by line and build
   a tree of `Block`s. A line ending with `:` at indentation 0 defines a *named block*
   (e.g. `main:`); following lines indented by 4 spaces are nested inside it. Top-level `arg $name default` declarations precede all named blocks. Other commands
   outside a block are syntax errors. Comments outside quotes are ignored.
2. **Compile.** `Scheduler::setScriptFromString/File()` calls
   `Interpreter::build(script.getNamedBlock("main"), pctx)`, which recursively builds an
   `ICommand` tree. The tree is validated using declared defaults at this point, so default-value and
   script errors are reported synchronously to the caller.
3. **Run.** `Scheduler::start(variables)` resolves the supplied overrides against declared defaults,
   builds a fresh command tree, and validates its numeric arguments synchronously before
   queueing the execution and returning a process id. The map argument is mandatory;
   `start({})` selects all defaults. The background thread picks it up, initializes the `RuntimeInfo` and runs
   the command tree with a `RunContext` that carries the `Stack`, the `ISystemModule` and
   callbacks.
4. **Report.** While running, the stack publishes line numbers, `print` output is appended
   to a ring buffer, and the final state is written to `RuntimeInfo` (`started`, `stopped`,
   `finishMessage`).

## Parser

- Only indentation-based structure is supported; indentation steps are exactly 4 spaces.
- Block definitions: `name:` at indentation 0.
- Nested content: indented by 4 spaces relative to its parent.
- Tokens are whitespace-separated; `ScriptLine` provides typed accessors:
  `arg()`, `argAsDouble()`, `argAsFloat()`, `argAsInt()` — all of which throw descriptive
  errors including the line number on misuse.

## Parameter binding

`ScriptVariables` is a `std::map<std::string, double>` with names without `$`.
`Script` stores the declaration defaults. `ParseContext` owns the effective values for
one build, merging overrides through `Script::resolveVariables()` and rejecting unknown
names and non-finite values. Numeric `ScriptLine` accessors resolve `$name` through this
map and preserve command-specific ranges and integer requirements. `argAsText()` binds
references in `print`, `display`, and `event` text using the same map and handles escaped dollars,
backslashes, and double quotes in a single pass. Quoted whitespace is preserved.

An uploaded `ActiveScript` holds the source/parsed blocks and default metadata. Each
`StartedScript` holds its own effective map and executable command tree. Commands retain
validated numeric inputs, so execution does not perform variable lookup and cannot see
changes in a caller's map or a later run. `ScriptInfo.variables` is derived from source;
`RuntimeInfo.variables` snapshots all effective values when a run is queued and retains
them when it finishes. Selecting another script clears runtime variable values.

## Interpreter and commands

`CommandFactory` is a singleton registry. On first use, `registerBasicBlocks()` and
`registerModuleBlocks()` register all available commands together with their
documentation metadata (`CommandInfo`). `CommandFactory::createDocumentation()` can
generate Markdown docs from this metadata.

- `NestedBlockCommand` — runs its child commands sequentially; pushes the first line
  onto the execution stack. A build-time depth counter limits nesting to 100 levels to
  catch infinite recursion.
- `LoopCommand` — `loop [times]`; with no argument loops forever, otherwise repeats
  0–1,000,000 times. The stop flag is checked on every iteration.
- `NamedBlockCommand` — invokes another named block as a subroutine (e.g. `my_measure`).
- `WaitCommand` — sleeps in 1-second chunks, checking the stop flag in between, so a stop
  request interrupts a wait within at most 1 second.
- `PrintCommand` — binds its text through `argAsText()` and forwards the rendered text
  to the output callback during execution. Display text uses the same renderer.
- `EventCommand` — binds its text through `argAsText()` and calls the pure virtual
  `system->reporting()->reportEvent()` with source `Scheduler`. The reporting service queues delivery
  to registered report channels on a separate worker; events do not enter print output.
- Module commands (template `ModuleCommand<Impl, Input>`) — each `Impl` defines
  `parse()` (build time) and `run()` (execution time). `run()` invokes the corresponding
  `ISystemModule` method asynchronously, waits for the result and throws
  `"Command failed"` on failure.

## Scheduler threading model

- The foreground API (`setScript*`, `start`, `stop`, `getScript`, `getStatus`, `getRuntimeInfo`) is
  synchronized through the scheduler mutexes and atomic stop flags.
- A dedicated Poco background thread (`"scheduler.bg"`) runs the `Scheduler::run()` loop,
  which polls once per second for a queued script and executes it.
- Synchronization:
  - `scriptMutex` serializes script loading, binding/queueing, and the worker transition
    from pending to running,
  - `infoMutex` protects the `RuntimeInfo` and the lightweight `ScriptState`,
  - `bgScriptStarted` / `bgScriptStopped` are atomics used for the stop flag.
- **Stopping is cooperative.** `stop()` sets the atomic flag; commands observe it via
  `RunContext::checkRunning()` (checked at loop boundaries and inside `wait`) and abort by
  throwing `"Stopped"`. A module command that is already executing finishes first.
  After the script terminates, `stopScript()` powers down all hardware (lights off,
  heater off, cuvette pump, aerator and mixer stopped).
- Script end state is reported in `finishMessage`:
  - `"Successfully finished"` on normal completion,
  - `"Failed: <message>"` on error or stop.

## RuntimeInfo

`getStatus()` takes a small snapshot of `info.name` and `ScriptState`, without copying
the runtime buffers or acquiring `scriptMutex`. `GET /scheduler/status` serializes
only these two fields. State is tracked explicitly at selection, queueing, execution,
cancellation, and completion. Typed `ScriptStoppedException` cancellation distinguishes
`Stopped` from `Failed`; terminal states are published after cleanup under the usual
`scriptMutex` then `infoMutex` lock order. See the
[status API reference](Development.md#lightweight-script-status) for enum values.

| Field | Meaning |
|-------|---------|
| `processId` | Incrementing id assigned by `start(variables)`. |
| `name` | Script name. |
| `started` / `stopped` | Lifecycle flags. |
| `output` | Ring buffer of `print` output (max 100 lines). |
| `errors` | Reserved for error output. |
| `finishMessage` | `"Successfully finished"` or `"Failed: ..."`. |
| `startTime` | Timestamp of the last start. |
| `stack` | Current execution position as a vector of line numbers. |
| `variables` | Complete effective parameter values for this execution. |

## Recipes

`Recipes` manages recipe files in a writable folder:

- On construction, the content of a reference folder (built-in recipes) is copied into the
  writable folder.
- All `*.recipe` files are loaded recursively; subdirectories are encoded into recipe names
  using `|` as a separator, e.g. `testing/lights_on.recipe` → `testing|lights_on`.
- Names may contain only alphanumeric characters, `_` and `|` (validated to prevent path
  traversal when writing).
- `getRecipeContent()` derives declaration metadata from the stored text on retrieval.
  Drafts with parse errors remain readable with an empty variable map; selection still
  validates them and reports errors.
- `replaceRecipe()` writes (creating directories as needed), `deleteRecipe()` removes the
  file, `reload()` rescans the folder.

## Error handling

| Phase | Behaviour |
|-------|-----------|
| Parse / compile | Exception thrown synchronously from `setScriptFromString/File`. |
| Start | Unknown overrides, non-finite values, or invalid command inputs throw before queueing; busy state throws `ConflictException` (HTTP 409). |
| Run | Exception caught by the background thread; `finishMessage` is set to `"Failed: <message>"`. |
| Stop | Script aborts with `"Failed: Stopped"`; hardware is shut down. |

## REST transport

`ScriptDto.variables` carries defaults and `ScriptRuntimeInfoDto.variables` carries effective
values. `POST /scheduler/start` accepts an optional `ScriptStartDto` JSON object containing
`variables`. An absent body uses defaults for existing HTTP clients. The C++ scheduler API
requires an explicit map. `APIScheduler` maps both metadata fields and sends overrides in
the request body. Variable validation failures are `ArgumentException` (HTTP 400).

The scheduler accepts an optional `ILedPanel` for recipe illumination and cleanup, plus
an `onScriptFinished` hook. The REST server supplies the shared LED service and uses the
hook to release manager control after cleanup. `ManagerControlGuard` checks `Manager-Id`
on scheduler state-changing requests while control is active.
