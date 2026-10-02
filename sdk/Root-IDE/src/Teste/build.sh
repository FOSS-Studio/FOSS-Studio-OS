#!/bin/bash
# Build Teste
FRAMEWORK=/system/framework/framework.jar
mkdir -p out
javac -cp "$FRAMEWORK" src/*.java -d out/
jar cf "Teste.jar" -C out/ .
echo "Done: Teste.jar"
