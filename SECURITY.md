# Security Policy

## Scope & Credential Hygiene

- Never commit Wi-Fi SSIDs, Wi-Fi passwords, or `BLYNK_AUTH_TOKEN` values to source control.
- Store device credentials locally in `secrets.h` (excluded by `.gitignore`) using `secrets.h.example` as a template.
- Rotate any Blynk token or Wi-Fi passphrase immediately if exposed in logs or commits.

## Clinical & Safety Disclaimer

This repository is an educational/prototyping firmware project for ESP32 drop-rate monitoring and is **not** a certified medical device. Do not rely on it for clinical patient care without qualified regulatory validation and hardware fail-safes.

## Reporting a Vulnerability

Open a private security advisory on GitHub or contact the repository maintainer directly rather than posting credential leaks or exploit details in a public issue.
