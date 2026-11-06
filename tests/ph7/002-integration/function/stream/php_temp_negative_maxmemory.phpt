--TEST--
php://temp/maxmemory with a negative size is a ValueError on the calling function's second argument
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
$u = "php://temp/maxmemory:-3";
$calls = [
    fn() => fopen($u, "w+"),
    fn() => fopen("php://temp/maxmemory: -5", "w+"),
    fn() => file($u),
    fn() => new SplFileObject($u, "w"),
    fn() => file_put_contents($u, "x"),
    fn() => copy("data:,a", $u),
    fn() => readfile($u),
    fn() => fopen("php://filter/resource=$u", "r"),
    fn() => file_get_contents($u),
];
foreach ($calls as $i => $f) {
    try {
        $r = $f();
        echo "$i => ", get_debug_type($r), "\n";
    } catch (\Throwable $e) {
        echo "$i => ", get_class($e), ": ", $e->getMessage(), "\n";
    }
}
foreach (["php://temp/maxmemory:-0", "php://temp/maxmemory:abc", "php://temp/maxmemory:12xyz"] as $ok) {
    var_dump(is_resource(fopen($ok, "w+")));
}
?>
--EXPECT--
0 => ValueError: fopen(): Argument #2 ($mode) must be greater than or equal to 0
1 => ValueError: fopen(): Argument #2 ($mode) must be greater than or equal to 0
2 => ValueError: file(): Argument #2 ($flags) must be greater than or equal to 0
3 => ValueError: SplFileObject::__construct(): Argument #2 ($mode) must be greater than or equal to 0
4 => ValueError: file_put_contents(): Argument #2 ($data) must be greater than or equal to 0
5 => ValueError: copy(): Argument #2 ($to) must be greater than or equal to 0
6 => ValueError: readfile(): Argument #2 ($use_include_path) must be greater than or equal to 0
7 => ValueError: fopen(): Argument #2 ($mode) must be greater than or equal to 0
8 => ValueError: file_get_contents(): Argument #2 ($use_include_path) must be greater than or equal to 0
bool(true)
bool(true)
bool(true)
