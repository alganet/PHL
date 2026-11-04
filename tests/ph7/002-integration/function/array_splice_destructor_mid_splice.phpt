--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
array_splice abandons a splice whose array a destructor replaced
--FILE--
<?php
// When nothing reads array_splice()'s answer, php drops each removed element
// as it deletes it, so a destructor runs mid-splice and sees the array as it
// stands. A destructor that writes to the array or replaces it leaves the
// variable holding something else, and the splice is abandoned with an Error;
// one that only reads it changes nothing. When the answer is kept, the removed
// elements live on in it and nothing runs mid-splice.
class Hook {
    public function __construct(private Closure $f) {}
    public function __destruct() { ($this->f)(); }
}
function attempt(string $label, Closure $splice) {
    global $arr;
    try {
        $splice();
        echo "$label: done\n";
    } catch (Error $e) {
        echo "$label: ", $e->getMessage(), "\n";
    }
    echo '  ', json_encode($arr), "\n";
}
$arr = ['a' => 1, '3' => new Hook(function () { global $arr; for ($i = 0; $i < 3; $i++) $arr[$i] = $i; }), '2' => 2, 'x' => 9];
attempt('grows it', function () { global $arr; array_splice($arr, 1, 2); });
$arr = [1, new Hook(function () { global $arr; $arr = 'gone'; }), 2];
attempt('replaces it', function () { global $arr; array_splice($arr, 1, 1); });
$arr = [1, new Hook(function () { global $arr; $arr = null; }), 2];
attempt('nulls it', function () { global $arr; array_splice($arr, 0, 2, ['r']); });
$arr = [1, new Hook(function () { global $arr; echo '  sees ', json_encode($arr), "\n"; }), 2, 3];
attempt('reads it', function () { global $arr; array_splice($arr, 1, 1); });
$arr = [1, new Hook(function () { global $arr; $arr = null; }), 2];
attempt('keeps the answer', function () { global $arr; $kept = array_splice($arr, 1, 1); echo '  kept ', count($kept), "\n"; });
$arr = [5, 6, 7, 8];
attempt('no destructor', function () { global $arr; array_splice($arr, 1, 2, ['x', 'y', 'z']); });
--EXPECT--
grows it: Array was modified during array_splice operation
  {"a":1,"2":2,"x":9,"0":0,"1":1}
replaces it: Array was modified during array_splice operation
  "gone"
nulls it: Array was modified during array_splice operation
  null
  sees {"0":1,"2":2,"3":3}
reads it: done
  [1,2,3]
  kept 1
keeps the answer: done
  null
no destructor: done
  [5,"x","y","z",8]
