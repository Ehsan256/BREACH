# Authenticated handshake retry correction

A delayed credential-bearing HELLO could arrive after recovery completed and
mark the host's healthy player body disconnected again. The client could already
be READY while the host rejected its gameplay input. Every retry also increased
the join counter.

The host now preserves a healthy same-endpoint connection. A replacement
endpoint still reserves the existing vulnerable body until RCA, and an already
reserved body remains reserved. Only an endpoint change increases the recovery
join counter. WELCOME and the current reconnect state still reply to retries;
credentials, grace deadlines, damage, inventory and wire format are unchanged.

The new loopback regression sends an authenticated HELLO from the established
client socket and inspects the host before the client can hide the reservation
by replying RCA. It fails on the old handler and passes with the correction.
Focused validation passes 464 PvP and 80 networking checks. This is loopback
fault injection, rather than a physical two-PC test. The full-suite failure
that prompted the investigation, the deterministic reproducer, and focused
passing logs are retained with the [screen AO regression evidence](images/graphics/screen-ao/validation/).
