# Script argument runner

`test-arguments` loads a recipe file and runs it through `Scheduler` using virtual
modules. It prints the declared defaults, the effective argument values, script
output, and the final execution result. It does not connect to reactor hardware or
require the REST server.

## Build and run in one command

```sh
./scripts/honza-arguments.sh             # Use the recipe's default N
./scripts/honza-arguments.sh N=5         # Print five times
./scripts/honza-arguments.sh SMBR.Scheduler/recipes/example/parameters.recipe cycles=2 delay=0.1
```

The helper uses the standalone build in `build/test-arguments`, so it does not build
the CAN core service or web UI. It can be invoked from any working directory; custom
recipe paths are relative to the caller's directory.

## Build

From the repository root:

```sh
cmake -S SMBR.Tests/test-arguments -B build/test-arguments
cmake --build build/test-arguments -j 4
```

The main project also provides the `test-arguments` target.

## Run

```sh
build/test-arguments/test-arguments <script.recipe> [name=value ...]
```

Override names omit the `$` used in recipe source. Omitted arguments use the script's
defaults. Unknown names, duplicate overrides, invalid numeric values, and values that
violate a command's constraints produce an error and a nonzero exit code. Ctrl+C
requests cooperative cancellation.

The included recipe prints `Hello N from argument test` exactly `N` times, replacing
`$N` in its message with the effective argument value:

```sh
# Use the default N declared in the recipe.
build/test-arguments/test-arguments SMBR.Tests/test-arguments/recipes/print_n_times.recipe

# Override N: five prints.
build/test-arguments/test-arguments SMBR.Tests/test-arguments/recipes/print_n_times.recipe N=5

# N=0: no prints.
build/test-arguments/test-arguments SMBR.Tests/test-arguments/recipes/print_n_times.recipe N=0
```

You can also run any other recipe and supply multiple overrides, for example:

```sh
build/test-arguments/test-arguments SMBR.Scheduler/recipes/example/parameters.recipe cycles=2 delay=0.1
```
