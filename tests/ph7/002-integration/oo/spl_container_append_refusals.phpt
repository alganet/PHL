--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Appending to an SPL container answers with the container's own refusal
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
function attempt(string $label, callable $step): void {
    try {
        $step();
        echo "$label: done\n";
    } catch (Error $e) {
        echo "$label: ", $e->getMessage(), "\n";
    }
}
$slot = 1;

$fixed = new SplFixedArray(2);
attempt("fixed store", function () use ($fixed) { $fixed[] = 1; });
attempt("fixed nested", function () use ($fixed) { $fixed[]["k"] = 1; });
attempt("fixed compound", function () use ($fixed) { $fixed[] .= "x"; });

$map = new WeakMap();
attempt("map store", function () use ($map) { $map[] = 1; });
attempt("map reference", function () use ($map, &$slot) { $map[] =& $slot; });
attempt("map compound", function () use ($map) { $map[] .= "x"; });

$list = new ArrayObject();
attempt("list store", function () use ($list) { $list[] = 1; });
attempt("list nested", function () use ($list) { $list[]["k"] = 1; });
attempt("list reference", function () use ($list, &$slot) { $list[] =& $slot; });
attempt("list compound", function () use ($list) { $list[] .= "x"; });
var_dump($list->getArrayCopy());
--EXPECTF--
fixed store: [] operator not supported for SplFixedArray
fixed nested: [] operator not supported for SplFixedArray
fixed compound: Cannot use object of type SplFixedArray as array
map store: Cannot append to WeakMap
map reference: Cannot append to WeakMap
map compound: Cannot use object of type WeakMap as array
list store: done

Notice: Indirect modification of overloaded element of ArrayObject has no effect in %s on line 24
list nested: done

Notice: Indirect modification of overloaded element of ArrayObject has no effect in %s on line 25
list reference: Cannot assign by reference to an array dimension of an object
list compound: done
array(2) {
  [0]=>
  int(1)
  [1]=>
  string(1) "x"
}
