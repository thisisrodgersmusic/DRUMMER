#!/bin/bash
set -euo pipefail
report=$(mktemp)
if ! "$@" 2>&1 | tee "$report"; then
    tail -45 "$report" | while IFS= read -r msg; do
        echo "::error::${msg//%/%25}"
    done
    exit 1
fi
