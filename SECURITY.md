# Security Policy

## Reporting

Please report security issues privately to the repository owner instead of
opening a public issue with credentials, broker addresses, or device data.

## Credential handling

- Never commit production MQTT credentials, APNs, signing keys, or firmware URLs.
- Inject secrets from the product configuration at runtime.
- The library does not log the password passed in `Ec800mMqttConfig`.
- The current release does not implement TLS certificate validation. Do not use
  plaintext MQTT over an untrusted public network.
