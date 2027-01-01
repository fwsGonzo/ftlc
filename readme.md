# FTLC fork

This is a specialized FTLC fork for libriscv game/service-based scripting

It contains special support for low-latency operations:
- `root` function attribute, signifying a host-callable function
- `dyncall` function attribute, which invokes a dyncall directly, clobbering only needed registers inline

It also has partial relinking support, which works well with huge projects (2M+ LOC)

All things added together, this is currently the fastest compiler for game scripting, both in compilation speed and API invocation speed.
