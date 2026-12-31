#!/bin/bash
# run.sh <seconds> <every>: newest build in the emulated Switch
cd /home/claude/steam/nx/src; . ../env.sh; ./mkromfs.sh >/dev/null; rm -f ci-build/ci-release-switch/impacto.nro; ninja -C ci-build/ci-release-switch 2>&1 | grep -E "error|undefined"
SD=/home/claude/eden/home/.local/share/eden/sdmc; cp ci-build/ci-release-switch/impacto.nro $SD/switch/sg-pc/sg-pc.nro; rm -f $SD/switch/sg-pc/log.txt; cd /home/claude/eden; timeout $(($1+60)) ./go.sh $1 $SD/switch/sg-pc/sg-pc.nro $2 >/dev/null 2>&1; ls x_* | wc -l; tail -${3:-25} $SD/switch/sg-pc/log.txt | cut -c1-260
