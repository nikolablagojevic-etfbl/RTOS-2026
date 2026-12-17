#!/bin/bash
PROJECT=$(cd "$(dirname "$0")/.." && pwd)
PROGRAM="$PROJECT/build/fuse_factory"
PASSED=0
FAILED=0
FS_PID=""

if [ ! -x "$PROGRAM" ]; then
    echo "build/fuse_factory not found. Build first: cmake --build build"
    exit 1
fi

TMP=$(mktemp -d /tmp/fuse_factory_test.XXXXXX)
MNT="$TMP/mnt"
L="$MNT/line-1"
A="$L/motor-a"
B="$L/motor-b"

ok()   { echo "  ok    $1"; PASSED=$((PASSED + 1)); }
fail() { echo "  FAIL  $1"; FAILED=$((FAILED + 1)); }

expect_output() {
    local got
    got=$(bash -c "$3" 2>&1)
    if [ "$got" = "$2" ]; then
        ok "$1"
    else
        fail "$1 (expected: \"$2\", got: \"$got\")"
    fi
}

expect_ok() {
    local got
    if got=$(bash -c "$2" 2>&1); then
        ok "$1"
    else
        fail "$1 (got: \"$got\")"
    fi
}

expect_error() {
    local got
    if got=$(bash -c "$3" 2>&1); then
        fail "$1 (the command succeeded, expected \"$2\")"
    elif echo "$got" | grep -q "$2"; then
        ok "$1"
    else
        fail "$1 (expected: \"$2\", got: \"$got\")"
    fi
}

mount_fs() {
    (cd "$TMP" && exec "$PROGRAM" "$@" -f "$MNT" > "$TMP/fs.log" 2>&1) &
    FS_PID=$!
    for i in $(seq 50); do
        if mountpoint -q "$MNT"; then
            return 0
        fi
        sleep 0.1
    done
    echo "Could not mount. Program output:"
    cat "$TMP/fs.log"
    exit 1
}

unmount_fs() {
    fusermount3 -u "$MNT" 2>/dev/null
    wait "$FS_PID" 2>/dev/null
    FS_PID=""
}

cleanup() {
    if [ -n "$FS_PID" ]; then
        fusermount3 -u "$MNT" 2>/dev/null
        kill "$FS_PID" 2>/dev/null
        wait "$FS_PID" 2>/dev/null
    fi
    case "$TMP" in
        /tmp/fuse_factory_test.*) rm -rf "$TMP" ;;
    esac
}
trap cleanup EXIT
trap "exit 1" INT TERM

echo "[unit tests]"
cd "$PROJECT"
expect_ok "build/test_model passes" "./build/test_model"
expect_ok "build/test_config passes" "./build/test_config"

mkdir -p "$MNT"
cp -r "$PROJECT/config" "$TMP/"
sed -i 's#<ParameterRef name="acceleration"/>#&\n    <ParameterRef name="temperatureLimit"/>#' \
    "$TMP/config/controllers/motor-a.xml"

echo "[start-up]"
expect_error "unknown role is refused" "unknown role" "cd $TMP && $PROGRAM --role=boss -f $MNT"
expect_error "--role without a value is refused" "needs a value" "cd $TMP && $PROGRAM -f $MNT --role"

mount_fs

echo "[1] the tree from the XML is shown"
expect_output "root contains line-1" "line-1" "ls $MNT"
expect_output "line-1 contains motor-a and state" "motor-a
state" "ls $L"
expect_output "motor-a contains its parameters and state" "acceleration
state
temperature
temperatureLimit
velocity" "ls $A"
expect_output "motor-a is ready" "ready" "cat $A/state"
expect_output "line-1 is invalid" "invalid" "cat $L/state"
expect_output "temperature = 25.00" "25.00" "cat $A/temperature"
expect_output "FLOAT32 file size is 4" "4" "stat -c %s $A/temperature"
expect_output "read-only parameter: r--r--r--" "-r--r--r--" "stat -c %A $A/temperature"
expect_output "writeable parameter: rw-r--r--" "-rw-r--r--" "stat -c %A $A/temperatureLimit"
expect_output "controller: drwxr-xr-x" "drwxr-xr-x" "stat -c %A $A"
expect_error "unknown path" "No such file" "ls $MNT/nope"
expect_error "cat of a directory" "Is a directory" "cat $L"

echo "[2] mkdir creates a controller"
expect_ok "mkdir motor-b" "mkdir $B"
expect_output "motor-b contains only state" "state" "ls $B"
expect_error "mkdir of an existing name" "File exists" "mkdir $B"

echo "[3] a new controller is invalid"
expect_output "motor-b is invalid" "invalid" "cat $B/state"

echo "[4] touch adds parameters from the catalog"
expect_ok "touch temperature" "touch $B/temperature"
expect_output "motor-b is valid" "valid" "cat $B/state"
expect_output "temperature starts at its defaultValue" "25.00" "cat $B/temperature"
expect_error "name not in the catalog" "Invalid argument" "touch $B/foo"
expect_error "create an existing parameter with O_EXCL" "File exists" \
    "python3 -c \"import os; os.open('$B/temperature', os.O_CREAT | os.O_EXCL | os.O_WRONLY)\""

echo "[5] with all three required parameters the controller is ready"
expect_ok "touch velocity and acceleration" "touch $B/velocity $B/acceleration"
expect_output "motor-b is ready" "ready" "cat $B/state"

echo "[6] run is refused when the controller is not ready"
expect_error "run on line-1 (invalid)" "Invalid argument" "echo run > $L/state"
expect_ok "remove velocity from motor-b" "rm $B/velocity"
expect_error "run on motor-b (valid)" "Invalid argument" "echo run > $B/state"
expect_ok "add velocity again" "touch $B/velocity"
expect_error "stop in ready" "Invalid argument" "echo stop > $B/state"
expect_error "unknown command" "Invalid argument" "echo jump > $B/state"

echo "[7] run starts the simulation"
expect_ok "run motor-b" "echo run > $B/state"
expect_output "motor-b is running" "running" "cat $B/state"
expect_error "run in running" "Invalid argument" "echo run > $B/state"

echo "[8] the values change while running"
before="$(cat $B/temperature) $(cat $B/velocity) $(cat $B/acceleration)"
sleep 1.5
after="$(cat $B/temperature) $(cat $B/velocity) $(cat $B/acceleration)"
if [ "$before" != "$after" ]; then
    ok "values changed ($before -> $after)"
else
    fail "values did not change ($before)"
fi

echo "[9] velocity and acceleration are never negative"
negative=0
for i in 1 2 3 4 5 6; do
    sleep 0.5
    case "$(cat $B/velocity) $(cat $B/acceleration)" in
        *-*) negative=1 ;;
    esac
done
if [ $negative -eq 0 ]; then
    ok "6 samples over 3 s, none negative"
else
    fail "a negative velocity or acceleration was seen"
fi
expect_error "required parameter cannot be removed while running" "busy" "rm $B/velocity"
expect_ok "a non-required parameter can be added and removed while running" \
    "touch $B/torqueLimit && rm $B/torqueLimit"

echo "[10] stop"
expect_ok "stop motor-b" "echo stop > $B/state"
expect_output "motor-b is ready" "ready" "cat $B/state"

echo "[11] after stop: velocity and acceleration are 0, temperature is kept"
expect_output "velocity = 0.00" "0.00" "cat $B/velocity"
expect_output "acceleration = 0.00" "0.00" "cat $B/acceleration"
t1=$(cat "$B/temperature")
sleep 1
expect_output "temperature does not change after stop ($t1)" "$t1" "cat $B/temperature"
expect_ok "run and stop again" "echo run > $B/state && echo stop > $B/state"

echo "[12] writing a read-only parameter is refused"
expect_error "echo 5 > temperature" "Permission denied" "echo 5 > $A/temperature"
expect_error "echo 5 > velocity" "Permission denied" "echo 5 > $A/velocity"

echo "[13] types"
expect_ok "write 42.5 to temperatureLimit" "echo 42.5 > $A/temperatureLimit"
expect_output "temperatureLimit = 42.50" "42.50" "cat $A/temperatureLimit"
expect_error "text is refused" "Invalid argument" "echo abc > $A/temperatureLimit"
expect_output "the old value is kept" "42.50" "cat $A/temperatureLimit"
expect_error "append is refused" "Invalid argument" "echo 1 >> $A/temperatureLimit"

echo "[14] rm recalculates the state, state and running are protected"
expect_error "rm state" "Operation not permitted" "rm $B/state"
expect_error "rmdir of a controller with parameters" "not empty" "rmdir $B"
expect_ok "rm velocity" "rm $B/velocity"
expect_output "motor-b is valid" "valid" "cat $B/state"
expect_ok "rm temperature and acceleration" "rm $B/temperature $B/acceleration"
expect_output "motor-b is invalid" "invalid" "cat $B/state"
expect_ok "rmdir motor-b" "rmdir $B"
expect_error "motor-b is gone" "No such file" "ls $B"

echo "[chmod / chown]"
expect_error "chmod on a parameter" "Operation not permitted" "chmod 777 $A/temperature"
expect_error "chmod on a controller" "Operation not permitted" "chmod 700 $L"
expect_error "chown on a parameter" "Operation not permitted" "chown $(id -u):$(id -g) $A/velocity"
expect_error "chmod on an unknown path" "No such file" "chmod 777 $MNT/nope"

unmount_fs

echo "[role user]"
mount_fs --role=user
expect_output "user can read temperature" "25.00" "cat $A/temperature"
expect_ok "user can write temperatureLimit" "echo 50 > $A/temperatureLimit"
expect_error "user cannot mkdir" "Permission denied" "mkdir $B"
expect_error "user cannot add a parameter" "Permission denied" "touch $A/torque"
expect_error "user cannot remove a parameter" "Permission denied" "rm $A/temperatureLimit"
expect_ok "user can run and stop" "echo run > $A/state && echo stop > $A/state"
unmount_fs

echo "[role other]"
mount_fs --role=other
expect_output "other still sees all files" "acceleration
state
temperature
temperatureLimit
velocity" "ls $A"
expect_error "other cannot read temperature" "Permission denied" "cat $A/temperature"
expect_error "other cannot write temperatureLimit" "Permission denied" "echo 50 > $A/temperatureLimit"
expect_output "other can read state" "ready" "cat $A/state"
unmount_fs

echo "[unmount]"
mount_fs
echo run > "$A/state"
fusermount3 -u "$MNT"
for i in $(seq 30); do
    if ! kill -0 "$FS_PID" 2>/dev/null; then
        break
    fi
    sleep 0.1
done
if kill -0 "$FS_PID" 2>/dev/null; then
    fail "the program ends after unmount while a motor runs"
else
    ok "the program ends after unmount while a motor runs"
    FS_PID=""
fi

echo
if [ $FAILED -eq 0 ]; then
    echo "ALL $PASSED CHECKS PASSED"
    exit 0
else
    echo "$FAILED CHECK(S) FAILED, $PASSED passed"
    exit 1
fi
