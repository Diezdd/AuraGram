#!/bin/bash
set -e

echo "🚀 Starting AuraGram Installation Script..."
echo "=========================================="

# Function to check if a command exists
command_exists() {
    command -v "$1" >/dev/null 2>&1
}

# Detect OS and install dependencies
echo "📦 Step 1: Installing dependencies..."
if command_exists apt-get; then
    echo "🐧 Detected Debian/Ubuntu based system."
    sudo apt-get update
    sudo apt-get install -y cmake g++ libboost-all-dev libssl-dev libsqlite3-dev zlib1g-dev
elif command_exists pacman; then
    echo "🐧 Detected Arch Linux based system."
    sudo pacman -Syu --noconfirm cmake gcc boost boost-libs openssl sqlite zlib
elif command_exists brew; then
    echo "🍏 Detected macOS (Homebrew)."
    brew install cmake boost openssl sqlite zlib
else
    echo "⚠️ Unsupported package manager. Please install dependencies manually:"
    echo "cmake, g++, boost, openssl, sqlite3, zlib"
    exit 1
fi

echo "✅ Dependencies installed successfully!"
echo ""

echo "🔨 Step 2: Building AuraGram..."
# Go to the script's directory
DIR="$( cd "$( dirname "${BASH_SOURCE[0]}" )" && pwd )"
cd "$DIR"

# Configure and Build using CMake
cmake -B build -S .
cmake --build build -j$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 2)

echo "=========================================="
echo "🎉 AuraGram has been successfully built! 🎉"
echo "You can now run the unit tests from ./build (e.g. ./build/auragram_session_test)."
