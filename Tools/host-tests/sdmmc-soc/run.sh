#!/bin/bash
set -e
cd "$(dirname "$0")"
gcc -Wall -Werror -o /tmp/sdsoc t.c && /tmp/sdsoc
