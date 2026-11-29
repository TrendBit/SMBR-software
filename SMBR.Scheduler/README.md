# SMBR scripting language

Recipes control the reactor through device commands, loops, waits, and reusable named
blocks. Numeric parameters let the same recipe run with different settings.

## Syntax

- Define an entry block named `main:` at indentation zero.
- Indent commands and nested loop bodies with four spaces per level.
- Call another block by writing its name as a command. Blocks share script parameters.
- Write `loop`, without a colon, for repetition. There are no conditionals or arithmetic.
- Use `#` for whole-line or trailing comments. A `#` inside quoted text is literal.
- Use double quotes around text to preserve spaces. `print`, `display`, and `event` expand
  `$name` references and support the escape sequences described below.

```text
arg $cycles 10       # Default repetition count
arg $delay 2.5       # Seconds between samples
arg $light 0.1       # Illumination intensity

main:
    temperature 25
    loop $cycles
        sample
        wait $delay
    print "Finished"

sample:
    illumination $light 0 0 0
    mix 1 1200
    wait 1
    illumination 0 0 0 0
```

## Numeric parameters

Declare parameters before the first named block, without indentation:

```text
arg $cycles 10
arg $delay 2.5
```

Each declaration requires one finite numeric literal as its default. Names are
case-sensitive and follow `$[A-Za-z_][A-Za-z0-9_]*`. Duplicate declarations, declarations
inside or after named blocks, and defaults referring to another variable are rejected.

Use `$name` in any numeric command argument: `loop $cycles`, `wait $delay`,
`temperature $target`, or `pump $volume $flowrate`. Values are fixed for the entire run
and visible in every named block. They can also appear in `print`, `display`, and `event` text.
Assignment and arithmetic expressions such as `$delay + 1` are not supported.

All declared parameters have defaults and can be omitted when starting a recipe.
Every start merges its own overrides with the original defaults; overrides from a
previous run are never reused. Unknown override names and undeclared numeric references
are errors.

Command constraints also apply to parameters. For example, a loop count must be an
integer from 0 to 1,000,000: `cycles = 2.5` is rejected, while `cycles = 2.0` is accepted.
NaN, infinity, and out-of-range values are rejected. Defaults and supplied values
must satisfy the limits of each command that uses them. Invalid values are reported
before the recipe runs, with the command and source line in the error message.

## Text and string literals

Use `$name` inside text to insert an argument's effective value for the current run:

```text
arg $N 5

main:
    print "This is $N times test print"
    display "Cycles: $N"
    print "Literal dollar: \$N"
    print "Literal backslash: \\"
```

The first message is `This is 5 times test print`. The last two messages contain the
literal text `$N` and a single backslash, respectively. Numbers use compact formatting,
such as `5` or `2.5`.

| In recipe text | Printed character |
|---|---|
| `\$` | `$`, without starting an argument reference |
| `\\` | A single backslash |
| `\"` | A double quote |

Double quotes delimit text and are not printed. Spaces inside them are preserved.
Unquoted text also supports argument references and escapes; whitespace between
unquoted words is joined with a single space. Escape processing happens once, so
`\$N` stays literal even when `N` is declared.

An unescaped `$` must be followed by a declared name. Unknown names, unsupported or
incomplete escape sequences, and unclosed double quotes are reported before execution.

## Report events

Use `event` to send a message to the reactor's configured report channels:

```text
arg $cycles 3

main:
    loop $cycles
        event "Cycle starts"
        wait 1
    event "Finished $cycles cycles"
```

Events use source `Scheduler`. Their text supports the same argument references,
escapes, and quoting as `print`. A message is required; `event ""` sends an empty
message. Events are separate from the recipe's printed output.

Reporting happens asynchronously: the recipe continues after queueing the event
and does not wait for the output channel to finish. Output depends on the channels
configured for the reactor, such as the journal. If no channels are configured,
the event is discarded.

## Choosing argument values

When starting a recipe, you can supply values for its declared arguments. Use names
without `$` when supplying these values; the `$` prefix belongs in the recipe itself.
Arguments you leave out use their declared defaults.

For the recipe in the Syntax section, choosing `cycles` as 4 and `delay` as 1.5 runs the loop four
times with a 1.5-second wait after each sample. If you supply only `cycles`, the delay
stays at its default of 2.5 seconds.

Each run starts with the declared defaults and the values supplied for that run.
Values from a previous run are not reused, and values remain fixed until the run ends.

## Commands

Every numeric position below accepts a literal or a declared `$variable`.

| Command | Arguments and behavior |
|---|---|
| `loop [times]` | Repeat the indented body. Count is an integer from 0 to 1,000,000; omitted means forever. |
| `wait seconds` | Pause for 0–86,400 seconds, including fractional seconds. |
| `print text...` | Append text to script output and write it to the console. |
| `event text...` | Queue a report event with source `Scheduler` for the configured output channels. Supports argument references and escapes. |
| `display text...` | Set OLED custom text. No arguments clears the custom message. |
| `illumination i0 i1 i2 i3` | Set four LED intensities, each from 0 to 1. |
| `temperature target` | Set target temperature from −10 to 60 °C. |
| `heater_off` | Disable heating/cooling. |
| `mix seconds rpm` | Start mixing for 0–86,400 seconds at 0–10,000 RPM. |
| `pump volume flowrate` | Move −1,000–1,000 ml at 0–1,000 ml/min. Negative volume reverses direction. |
| `air volume flowrate` | Move 0–5,000 ml of air at 0–5,000 ml/min. |
| `measure_ojip length_ms samples gain` | Capture OJIP data: integer length 500–2,000 ms, integer samples 500–1,000, gain 1, 10, or 50. Does not export data. |
| `fluorometer_calibrate` | Start fluorometer calibration. |
| `spectrophotometer_calibrate` | Start spectrophotometer calibration. |

## Execution and stopping

Commands run in order. Pumping and mixing can continue after the recipe advances to
the next command. Setting a temperature chooses a target; it does not wait for that
temperature to be reached. Use explicit `wait` commands where needed.

Named blocks can call other named blocks. Direct and indirect recursion are rejected,
and nesting is limited to 100 levels. Blocks do not take arguments, and recipes cannot
import other recipe files.

Stopping takes effect between commands or within about one second during a `wait`.
A device command already in progress may need to finish first. Cancellation reports
`Failed: Stopped`; normal completion reports `Successfully finished`.

When a recipe finishes or is stopped, the reactor attempts to turn off illumination
and heating and stop the cuvette pump, aerator, and mixer. Wait for the previous run
to finish before selecting another recipe.

During identification blinking, the latest illumination setting requested by the
recipe is applied after blinking finishes.
