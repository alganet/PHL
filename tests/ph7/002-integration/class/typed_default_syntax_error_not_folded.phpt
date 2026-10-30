--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A typed default cut short by a syntax error is not evaluated
--FILE--
<?php
$cases = [
    'class F { private array $a = [ : ] ; }',
    'class F { private array $a = [ static ] ; }',
    'class F { const array A = [ : ] ; }',
    'class F { public int $a = "x"; public int $b = [ : ]; }',
    'class F { public int $a = "x"; }',
    'class F { public array $p = [ 1 ]; } echo count((new F)->p), "\n";',
];
$dir = sys_get_temp_dir() . '/phl-foldbad-' . getmypid();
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
class F { private array $a = [ : ] ; } => [Parse error: syntax error, unexpected token ":", expecting "]" @2] 255
class F { private array $a = [ static ] ; } => [Parse error: syntax error, unexpected token "]", expecting "::" @2] 255
class F { const array A = [ : ] ; } => [Parse error: syntax error, unexpected token ":", expecting "]" @2] 255
class F { public int $a = "x"; public int $b = [ : ]; } => [Parse error: syntax error, unexpected token ":", expecting "]" @2] 255
class F { public int $a = "x"; } => [Fatal error: Cannot use string as default value for property F::$a of type int @2|Stack trace:|#0 {main}] 255
class F { public array $p = [ 1 ]; } echo count((new F)->p), "\n"; => [1] 0
