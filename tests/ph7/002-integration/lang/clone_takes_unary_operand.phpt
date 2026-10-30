--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
clone takes a whole unary expression as its operand
--FILE--
<?php
$o = new stdClass;
var_dump(clone @$o);
var_dump(clone (object)['a' => 1]);
var_dump(!clone $o);
var_dump(clone clone $o);
$a = [$o];
var_dump(clone $a[0]);
$cases = [
    '$b = 1; $w = clone - $b;',
    '$a = new stdClass; $v = clone ! $a;',
    '$o = 1; $n = clone (int) $o;',
    '$j = 1; clone -- $j;',
    '$i = new stdClass; $j = clone $i++;',
    '$i = 1; $x = clone $i--;',
    '$o = new stdClass; $x = clone +$o;',
    '$o = new stdClass; $x = clone ~$o;',
    '$o = new stdClass; $x = - clone - $o;',
    '$o = new stdClass; $x = clone $o ** 2;',
    '$x = clone - ;',
];
$dir = sys_get_temp_dir() . '/phl-cloneunary-' . getmypid();
@mkdir($dir);
foreach ($cases as $src) {
    file_put_contents("$dir/t.php", "<?php\n$src\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n -d display_errors=1 -d log_errors=0 ' . escapeshellarg("$dir/t.php") . ' 2>&1', $out, $rc);
    $out = array_values(array_filter(array_map(fn($l) => preg_replace(['/ in \S+ on line (\d+)/', '/ in \S+:(\d+)$/'], [' @$1', ' @$1'], $l), $out), fn($l) => $l !== ''));
    echo $src, " => [", $out[0] ?? '', "] ", $rc, "\n";
}
unlink("$dir/t.php");
rmdir($dir);
?>
--EXPECT--
object(stdClass)#2 (0) {
}
object(stdClass)#3 (1) {
  ["a"]=>
  int(1)
}
bool(false)
object(stdClass)#2 (0) {
}
object(stdClass)#2 (0) {
}
$b = 1; $w = clone - $b; => [Fatal error: Uncaught TypeError: clone(): Argument #1 ($object) must be of type object, int given @2] 255
$a = new stdClass; $v = clone ! $a; => [Fatal error: Uncaught TypeError: clone(): Argument #1 ($object) must be of type object, false given @2] 255
$o = 1; $n = clone (int) $o; => [Fatal error: Uncaught TypeError: clone(): Argument #1 ($object) must be of type object, int given @2] 255
$j = 1; clone -- $j; => [Fatal error: Uncaught TypeError: clone(): Argument #1 ($object) must be of type object, int given @2] 255
$i = new stdClass; $j = clone $i++; => [Fatal error: Uncaught TypeError: Cannot increment stdClass @2] 255
$i = 1; $x = clone $i--; => [Fatal error: Uncaught TypeError: clone(): Argument #1 ($object) must be of type object, int given @2] 255
$o = new stdClass; $x = clone +$o; => [Fatal error: Uncaught TypeError: Unsupported operand types: stdClass * int @2] 255
$o = new stdClass; $x = clone ~$o; => [Fatal error: Uncaught TypeError: Cannot perform bitwise not on stdClass @2] 255
$o = new stdClass; $x = - clone - $o; => [Fatal error: Uncaught TypeError: Unsupported operand types: stdClass * int @2] 255
$o = new stdClass; $x = clone $o ** 2; => [Fatal error: Uncaught TypeError: Unsupported operand types: stdClass ** int @2] 255
$x = clone - ; => [Parse error: syntax error, unexpected token ";" @2] 255
