#!/bin/bash

# set to the pick SDK path

echo $PICO_SDK_PATH

mkdir Build2040
cd Build2040
cmake -DPICO_BOARD=pico ..
make -j7
cd ..

mkdir Build2350
cd Build2350
cmake -DPICO_BOARD=pico2 ..
make -j7
cd ..



