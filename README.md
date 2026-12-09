# LiteVT

A lightweight VTuber app designed for low specification overhead and smooth integration.

> **Note:** This project is still under development. Contributions are welcome!

## Tech Stack

- Tauri
- C++
- Svelte

### Assets

- [lbfmodel.yaml](https://github.com/iyanarmanda/lite-vt/releases/tag/models-v1)

## Usage

Install dependencies:
```sh
pnpm install
```

Development mode:
```sh
pnpm tauri dev
```

Build without bundling:
```
pnpm tauri build --no-bundle
```

Run release binary:
```
./src-tauri/target/release/lite-vt
```

## Models

The model used for testing is:

- [Ren Fooster](https://www.live2d.com/en/learn/sample/ren-foster/)

## License

This project is MIT licensed

