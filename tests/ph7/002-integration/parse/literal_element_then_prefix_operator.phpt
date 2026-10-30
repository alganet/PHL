--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A prefix operator after an element of an unclosed literal is the token php names
--FILE--
<?php
$cases = [
    '$a = [1, 2 clone ;',
    '$a = [1, 2 ! ;',
    '$a = [1, 2 @ ;',
    '$a = [1, 2 ~ ;',
    '$a = [1, 2 (int) ;',
    '$a = [1, f() new ;',
    '$a = [1, 2 self::X ;',
    'list($a, $b parent = 1;',
    '$a = array(1, 2 clone $y ;',
    '$a = [new stdClass, clone new stdClass, !0, @f(), ~1, (int)"1"]; echo count($a), "\n"; function f() {}',
];
$dir = sys_get_temp_dir() . '/phl-litpre-' . getmypid();
@mkdir($dir);
foreach ($cases as $src) {
    file_put_contents("$dir/t.php", "<?php\n$src\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n -d display_errors=1 -d log_errors=0 ' . escapeshellarg("$dir/t.php") . ' 2>&1', $out, $rc);
    $out = array_values(array_filter(array_map(fn($l) => preg_replace('/ in \S+ on line (\d+)/', ' @$1', $l), $out), fn($l) => $l !== ''));
    echo $src, " => [", implode("|", $out), "] ", $rc, "\n";
}
unlink("$dir/t.php");
rmdir($dir);
?>
--EXPECT--
$a = [1, 2 clone ; => [Parse error: syntax error, unexpected token "clone", expecting "]" @2] 255
$a = [1, 2 ! ; => [Parse error: syntax error, unexpected token "!", expecting "]" @2] 255
$a = [1, 2 @ ; => [Parse error: syntax error, unexpected token "@", expecting "]" @2] 255
$a = [1, 2 ~ ; => [Parse error: syntax error, unexpected token "~", expecting "]" @2] 255
$a = [1, 2 (int) ; => [Parse error: syntax error, unexpected token "(int)", expecting "]" @2] 255
$a = [1, f() new ; => [Parse error: syntax error, unexpected token "new", expecting "]" @2] 255
$a = [1, 2 self::X ; => [Parse error: syntax error, unexpected identifier "self", expecting "]" @2] 255
list($a, $b parent = 1; => [Parse error: syntax error, unexpected identifier "parent", expecting ")" @2] 255
$a = array(1, 2 clone $y ; => [Parse error: syntax error, unexpected token "clone", expecting ")" @2] 255
$a = [new stdClass, clone new stdClass, !0, @f(), ~1, (int)"1"]; echo count($a), "\n"; function f() {} => [6] 0
