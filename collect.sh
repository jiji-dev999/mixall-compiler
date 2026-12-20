#!/usr/bin/env bash

OUT_FILE="mixall-compiler_files.txt"
: > "$OUT_FILE"

while IFS= read -r -d '' file; do
    {
        echo "==========================================================="
        echo "FILE: $file"
        echo "==========================================================="
        cat "$file"
        echo -e "\n"
    } >> "$OUT_FILE"
done < <(find . -type f \( -name "*.c" -o -name "*.h" -o -name "*.mxa" -o -wholename "./tools/*.sh" -o -wholename "./tests/tools/*.sh" \) -print0 | sort -z)

echo " Project Exported : $OUT_FILE"