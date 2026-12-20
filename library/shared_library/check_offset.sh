#!/bin/bash --

set -u

# Check the stubs against the function table: every stubs_*.c must call
# the slot of clib4_vectors.h that holds the function of the same name, and
# no two stubs may call the same slot. Slots without a stub, and unused
# slots, are allowed. Run it in library/shared_library.
#
# If any argument is provided to this script, then it provides the
# current largest offset

# The first vector is at offset 60, after the struct Interface fields.
first_offset=60

stubs=$(find . -name "stubs_*.c" -and -not -name "stubs_common.c" | sort)

# 1. Every stub must have an offset.
for stub in $(grep -L '^[[:space:]]*Clib4Call(.*, *[0-9]\+ *);' $stubs)
do
    echo >&2 "Did not expect \"$stub\" to not have an offset"
    exit 1
done

calls=$(sed -n 's/^[[:space:]]*Clib4Call([[:space:]]*\([A-Za-z0-9_]*\)[[:space:]]*,[[:space:]]*\([0-9]\+\)[[:space:]]*);.*/\1 \2/p' $stubs)

# 2.a If an argument was given, display the largest offset
if [[ $# -gt 0 ]]
then
    largest=$(cut -d ' ' -f 2 <<< "$calls" | sort -n | tail -n 1)
    echo "The largest offset is \"$largest\""
    exit 0
fi

# 2.b Otherwise, number the table's slots: every "(void *) (name)" line is
#     one slot, also "(void *) CLASSIC_ABI(name)" and the unused
#     "(void *) (0)" ones.
declare -A slot_of
offset=$first_offset
while read -r name
do
    if [[ -z "${slot_of[$name]:-}" ]]
    then
	slot_of[$name]=$offset
    fi
    offset=$(( offset + 4 ))
done < <(sed -n 's/^[[:space:]]*(void \*)[[:space:]]*[A-Z_]*[[:space:]]*([[:space:]]*\([A-Za-z0-9_]*\)[[:space:]]*).*/\1/p' clib4_vectors.h)

if (( offset == first_offset ))
then
    echo >&2 "Did not find any slots in clib4_vectors.h"
    exit 1
fi

# 3. Check each stub's offset against the slot of its name.
declare -A name_at
status=0
while read -r name stub_offset
do
    if [[ -n "${name_at[$stub_offset]:-}" ]]
    then
	echo >&2 "$name: offset $stub_offset is also used by ${name_at[$stub_offset]}"
	status=2
    fi
    name_at[$stub_offset]=$name

    if [[ -z "${slot_of[$name]:-}" ]]
    then
	echo >&2 "$name: offset $stub_offset, but $name is not in clib4_vectors.h"
	status=2
    elif (( ${slot_of[$name]} != stub_offset ))
    then
	echo >&2 "$name: offset $stub_offset, but its slot is at offset ${slot_of[$name]}"
	status=2
    fi
done <<< "$calls"

exit $status
