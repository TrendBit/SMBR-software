# SMBR scripting: developer guide

For recipe syntax, arguments, and command behavior, see the [end-user scripting
guide](../README.md). Internal components and threading are described in
[Architecture.md](Architecture.md).

## C++ scheduler API

The `$` prefix is part of recipe syntax. C++ and JSON maps use plain names, without `$`.

`IScheduler`, `Scheduler`, and `APIScheduler` accept a `ScriptVariables` map
(`std::map<std::string, double>`). The argument is mandatory:

```cpp
scheduler.start({{"cycles", 4}, {"delay", 1.5}});
scheduler.start({});  // Use every declared default.
```

`ScriptInfo.variables` contains all declared names and defaults derived from the source.
`RuntimeInfo.variables` contains the complete effective map for the queued/current run,
including defaults. It is retained after completion or cancellation, and cleared when
another recipe is selected. Invalid overrides do not replace the previous runtime info.

## Validation and execution

Loading a script parses its declarations and validates the command tree reachable from
`main` using the defaults. `start(variables)` merges the overrides with those defaults,
builds a fresh executable tree, and validates numeric arguments before queueing the run.
Commands retain their bound inputs; execution does not evaluate variable expressions.

`ScriptLine::argAsText()` renders `print`, `display`, and `event` text from the same effective
variable map. String references and escape sequences are resolved during command-tree
construction, both for default validation at load time and with overrides at start.
Undefined references, malformed escapes, and unclosed quotes raise `ArgumentException`
with the command and source line. Rendering is a single pass: escaped dollars cannot
be expanded again. Double values use locale-independent, shortest round-trip formatting
through `std::to_chars`, so integer values print without an added decimal suffix.

Unknown override names and non-finite values are rejected even for unused declarations.
Integer arguments require exact integer values. Command-specific ranges are checked
after resolving references. Invalid starts leave the previous runtime information intact
and do not issue hardware commands.

The queued execution owns a copy of the effective values. All declared arguments,
including unused ones, are present in `RuntimeInfo.variables`. The map remains available
after success, failure, or cancellation and is cleared when another script is selected.

Module commands wait for an API future, which can represent request completion rather
than completion of the physical operation. `stop()` requests cooperative cancellation;
an in-flight future is not interrupted. Runtime completion may be published before
hardware cleanup finishes, so a reported stopped state does not immediately guarantee
that another run can start.

## Report events

The `event` command binds its text during command-tree construction, then calls
`system->reporting()->reportEvent({"Scheduler", text})` during execution. It does not
append to `RuntimeInfo.output`. Loading and validating a script never emits an
event. Missing messages, undefined references, and malformed string syntax are
reported before the run starts; an explicitly quoted empty message is allowed.

`IReporting` declares `reportEvent(Event)` and the channel registration methods
as pure virtual. `ISystemModule` exposes the pure virtual `reporting()` accessor.
CAN and virtual systems return their shared `ReportChannels` implementation;
the proxy forwards the accessor to its wrapped system. Configure destinations with
`system->reporting()->registerReportChannel`, for example with a `JournalReportChannel`. No output
channel is added automatically by the scripting command. See the
[reporting developer guide](../../SMBR.Report/README.md) for channel setup,
queueing, delivery, and error handling.

The example recipe is [events.recipe](../recipes/example/events.recipe).
`scheduler-events` tests the recipe through the production virtual system,
argument overrides, escaped text, validation errors, and scheduler execution.

## REST integration

After selecting a recipe with `POST /scheduler/recipe/{recipeName}`, start it with:

```http
POST /scheduler/start
Content-Type: application/json

{"variables": {"cycles": 4, "delay": 1.5}}
```

An absent body, `{}`, or `{"variables": {}}` uses all defaults. JSON values must be
numbers. Invalid declarations, names, or values return HTTP 400. Starting or selecting
while a run is queued/running returns HTTP 409. While manager control is active,
state-changing requests also require the matching `Manager-Id` header.

Both `GET /scheduler/recipe` and `GET /recipes/{recipeName}` expose defaults:

```json
{"name":"example","content":"...","variables":{"cycles":10,"delay":2.5}}
```

`GET /scheduler/runtime` exposes effective values under the same `variables` field,
for example `{"cycles":4,"delay":2.5}` when only `cycles` was overridden. The C++
`APIScheduler` client sends overrides and reads both metadata maps. Saved drafts with
parse errors remain readable through the recipe endpoint, with an empty `variables`
map; selection reports the validation error.

## Building and testing

Run the commands below from the repository root. These tests use fake modules and do
not access a reactor.

```sh
cmake -S SMBR.Scheduler/tests -B /tmp/smbr-scheduler-tests
cmake --build /tmp/smbr-scheduler-tests -j 4
ctest --test-dir /tmp/smbr-scheduler-tests --output-on-failure
```

REST tests require the project's oatpp dependencies and Python 3. To run just the
scheduler tests, configure with `-DSMBR_TEST_REST=OFF`.

To load and run a recipe manually with `name=value` overrides, use the standalone
[test-arguments runner](../../SMBR.Tests/test-arguments/README.md).

The [honza-arguments.sh helper](../../scripts/honza-arguments.sh) builds the standalone
runner and runs the bundled print example. It also accepts a recipe path and overrides:

```sh
./scripts/honza-arguments.sh N=5
./scripts/honza-arguments.sh SMBR.Scheduler/recipes/example/parameters.recipe cycles=2 delay=0.1
```

## Generating the end-user guide

The [template](../../SMBR.Utilities/script-doc-generator/template.md) contains recipe
syntax, examples, argument rules, and execution behavior. The generator inserts command
reference entries from `CommandFactory` at `{{__COMMANDS__}}`. Keep API integration,
implementation details, compilation, and testing instructions in this developer guide.

Using an already configured native build:

```sh
cmake --build build/native --target script-doc-generator -j 4
build/native/SMBR.Utilities/script-doc-generator/script-doc-generator \
    SMBR.Utilities/script-doc-generator/template.md > SMBR.Scheduler/README.md
```
