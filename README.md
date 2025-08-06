# CRC Demonstration Dashboard (C++ Backend)

MIT License
Copyright (c) 2025 Rohit Nair

## Overview
This project demonstrates real-time error detection in network communications using various checksum and CRC algorithms. It features a C++ backend (WebSocket server) and a modern JavaScript frontend for interactive simulation and visualization.

## Features
- Multiple checksum/CRC algorithms (CRC-32, CRC-16, CRC-8, IP Header Checksum, Fletcher-16, Summation)
- Configurable error models (single-bit flip, burst error, truncated frame, giant frame)
- Adjustable error rate
- Real-time statistics and logs
- Message inspector for original, transmitted, and received payloads

## Author
Rohit Nair

## License
MIT License (see headers in all source files)

## CMake Configuration & Build Instructions

### Prerequisites
- C++11 or newer compiler
- CMake >= 3.10
- Git (for submodule management)
- The backend dependencies (websocketpp and nlohmann/json) are now included as git submodules.

## Cloning the Repository (with Submodules)
To clone this repository and initialize submodules, use:
```bash
git clone --recurse-submodules https://github.com/nairrohit83/crc_demo.git
```
Or, if you already cloned without submodules:
```bash
git submodule update --init --recursive
```

## Adding/Updating Submodules (for maintainers)
To add the dependencies as submodules (already done in this repo):
```bash
git submodule add https://github.com/nlohmann/json.git backend_cpp/include/nlohmann/
git submodule add https://github.com/zaphoyd/websocketpp.git backend_cpp/include/websocketpp
```
To update submodules to the latest commit:
```bash
git submodule update --remote
```

### Build Steps
```bash
cd backend_cpp
mkdir -p build
cd build
cmake ..
make
```

### Run Backend Server
```bash
./crc_server
```

## Frontend Usage
- Open `frontend/index.html` in a browser, or use a local HTTP server (recommended for WebSocket).
- Example (from project root):
```bash
cd frontend
python3 -m http.server 8080
```
- Then visit [http://localhost:8080](http://localhost:8080) in your browser.

## UI Showcase

Here's a look at how the user interface works:

![A screenshot of the application UI](Screenshot%20From%202025-07-29%2013-54-04.png)

## Usage Instructions
- Configure message, algorithm, error model, and error rate in the UI.
- Click **Start** to begin simulation.
- Click **Stop** to pause simulation.
- Click **Reset Stats** to clear statistics and logs.
- View live logs, statistics, and message inspector for real-time feedback.

## Project Structure
- `backend_cpp/` - C++ backend server
- `frontend/` - JavaScript/HTML/CSS frontend

## Contribution
Feel free to fork, modify, and contribute under the terms of the MIT License.

## Contact
Author: Rohit Nair
