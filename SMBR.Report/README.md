# Event reporting (developer documentation)

`IReporting` declares the reporting API as pure virtual methods:

```cpp
virtual void registerReportChannel(std::string name, IReportChannel::Ptr channel) = 0;
virtual void unregisterReportChannel(std::string name) = 0;
virtual std::set<std::string> listReportChannels() = 0;
virtual void reportEvent(Event event) = 0;
```

`ISystemModule` exposes only a pure virtual accessor for this subsystem:

```cpp
virtual IReporting::Ptr reporting() = 0;
```

Both interfaces own no state. `ReportChannels` implements `IReporting` in the base
`SMBR` library. CAN and virtual systems each retain one shared reporting service;
repeated calls to `reporting()` return that same instance. The proxy forwards the
accessor to its wrapped system.

## Registering channels

Link the application with `SMBR.Report` to use the journal channel:

```cpp
#include <SMBR/ISystemModule.hpp>
#include <SMBR/JournalReportChannel.hpp>

void configureReports(ISystemModule::Ptr system) {
    auto reporting = system->reporting();
    reporting->registerReportChannel("journal", std::make_shared<JournalReportChannel>());
    auto names = reporting->listReportChannels(); // {"journal"}
    reporting->unregisterReportChannel("journal");
}
```

Names must be nonempty and channels must be nonnull; invalid registration throws
`std::invalid_argument`. Registering an existing name replaces its channel.
Removing an unknown name has no effect. The reporting service retains shared ownership of
registered channels. No channels are registered automatically.

## Producing and delivering events

An event owns its source and message:

```cpp
struct Event {
    std::string source;
    std::string text;
};
```

Producers enqueue events through the reporting interface:

```cpp
system->reporting()->reportEvent({"Scheduler", "Script finished"});
```

`IReporting::reportEvent(Event)` is pure virtual and implemented by `ReportChannels`.
The script command `event "message"` uses this method with source `Scheduler` and the rendered
message text. It emits only during execution, without adding to script print
output. Hardware event producers must explicitly enqueue their events.

The dispatcher copies the currently registered destinations when an event is
enqueued. Replacement and removal affect subsequent events; queued events still
reach their original destinations. An event with no destinations is discarded.
Registration, removal, listing, and enqueueing are safe for concurrent callers.

One worker delivers events in queue order to all captured destinations. Channel
I/O runs on that worker. A channel implements `void event(Event) override` and
may throw on failure; the dispatcher logs the failure and continues with the
other channels and subsequent events. There are no retries. A slow channel
delays all later deliveries. If a channel instance is shared by several reporting services,
its implementation must support concurrent calls from their workers.

`IReporting::Ptr` gives shared ownership of the reporting service, which can
outlive its system. Releasing the last owner drains the queue and joins the
worker. Stop event producers before releasing that owner, and ensure channel
calls can finish. The queue is in memory, unbounded, and does not survive process
termination.

## Console output

`ConsoleReportChannel` writes each event to standard output as `[source] text`,
followed by a newline, and flushes the stream immediately. For example:

```text
[Scheduler] Cycle starts
```

Register it through the reporting interface:

```cpp
#include <SMBR/ConsoleReportChannel.hpp>

system->reporting()->registerReportChannel("console", std::make_shared<ConsoleReportChannel>());
```

The channel serializes concurrent calls on the same instance so its event writes
do not interleave. Stream failures throw an exception, which the dispatcher handles
like other channel failures. Registration is explicit, and console output can be
used alongside the journal channel.

## Journal output

`JournalReportChannel` uses `sd_journal_sendv` with these fields:

| Field | Value |
| --- | --- |
| `MESSAGE` | `Event::text` |
| `SMBR_SOURCE` | `Event::source` |
| `SYSLOG_IDENTIFIER` | `SMBR` |
| `PRIORITY` | `6` (info) |

Explicit field lengths preserve message bytes, including newlines, percent
signs, embedded NULs, and trailing whitespace. Negative journal API results
become `std::system_error`. Successful submission does not acknowledge storage;
the journal API also returns success when its socket is absent. See the
[systemd API documentation](https://www.freedesktop.org/software/systemd/man/latest/sd_journal_send.html).

For example, inspect scheduler reports with:

```sh
journalctl SYSLOG_IDENTIFIER=SMBR SMBR_SOURCE=Scheduler
```

Building `SMBR.Report` requires `pkg-config` and the systemd development package
(`libsystemd-dev` on Ubuntu). The base interfaces and dispatcher do not depend
on systemd.

## Tests

From the repository root:

```sh
cmake -S SMBR.Report/tests -B build/report-tests -DCMAKE_BUILD_TYPE=Debug
cmake --build build/report-tests -j4
ctest --test-dir build/report-tests --output-on-failure
```

Tests cover named registration, virtual-system integration, destination
snapshots, asynchronous delivery, queue draining, concurrent producers, and
channel failures. Journal tests replace the native submission function to check
field bytes and error handling without a running journal daemon. Console tests
capture standard output and check asynchronous delivery, formatting, concurrent
writes, and output failure handling.
