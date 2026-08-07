# Contributing

1. Keep the transport layer independent from customer business protocols.
2. Do not add dynamic allocation or blocking waits to the state machine.
3. Compile with `-Wall -Wextra -Wpedantic -Wconversion -Wshadow`.
4. Add parser tests for every new EC800M URC or response format.
5. Never commit real credentials, identifiers, server addresses, or signing keys.
