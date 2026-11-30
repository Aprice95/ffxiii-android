#!/bin/zsh
# Launch Ghidra 12.2 with the JDK 25 it requires (system default is 21).
export JAVA_HOME="$(brew --prefix openjdk@25)/libexec/openjdk.jdk/Contents/Home"
exec "$(dirname "$0")/ghidra_12.2_PUBLIC/ghidraRun" "$@"
