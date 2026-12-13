# Brood Swarm v26

This branch contains the standalone Brood client based on upstream d08a6b8ce3eecb58d2ee862a6b89a9e4b21ad397. It includes the five original nations and Brood Swarm. Brood uses Roman gameplay with its own graphics, animations, portraits and building entrances.

Clone with submodules and follow the platform build instructions in the repository README.

```sh
git clone --branch brood-v26 --recurse-submodules https://github.com/KristianHlavaty/s25clientBrood.git
```

Disable the upstream updater with `-DRTTR_BUILD_UPDATER=OFF`. Keep the complete data/RTTR tree, including brood-standalone and the addon overrides. Supply your own Settlers II DATA and GFX. Use matching builds on every multiplayer peer. A normal Git build can report a different revision from the packaged v26 release.

The Windows installer source requires a separately prepared package manifest and payload. The [v26 changes](CHANGELOG.md) describe the last placement update. Earlier graphics and naval changes are included in the branch.

The original v26 build passed 448 tests and two 20,000-frame multiplayer runs on one PC with mock graphics. Live worker entrance checks remain unconfirmed.
