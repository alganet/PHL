--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A userland wrapper stream left open is closed at the end of the script, newest first
--FILE--
<?php
$pre = 'class W { public $context; public $n; static $hook;
 function stream_open($p, $m, $o, &$op) { $this->n = substr($p, 5); return true; }
 function stream_read($c) { return ""; } function stream_eof() { return true; }
 function stream_close() { echo "close ", $this->n, "\n"; if (W::$hook) (W::$hook)($this->n); }
 function dir_opendir($p, $o) { $this->n = substr($p, 5); return true; } function dir_readdir() { return false; }
 function dir_closedir() { echo "closedir ", $this->n, "\n"; return true; }
 function __destruct() { echo "dtor ", $this->n, "\n"; } }
stream_wrapper_register("sw", "W");';
$cases = [
    '$a = fopen("sw://a", "r"); $d = opendir("sw://d"); $c = fopen("sw://c", "r"); echo "end\n";',
    '$a = fopen("sw://a", "r"); $b = fopen("sw://b", "r"); fclose($a); unset($b); $c = fopen("sw://c", "r"); echo "end\n";',
    '$a = fopen("sw://a", "r"); register_shutdown_function(function () { echo "shutdown\n"; }); exit("bye\n");',
    '$a = fopen("sw://a", "r"); function f(int $x) {} f("x");',
    '$a = fopen("sw://a", "r"); eval("blah blah");',
    '$a = fopen("sw://a", "r"); $o = new stdClass; $o->h = fopen("sw://o", "r"); echo "end\n";',
    'function g() { static $s; $s = fopen("sw://s", "r"); } g(); $a = fopen("sw://a", "r"); echo "end\n";',
    '$a = fopen("sw://a", "r"); $b = fopen("sw://b", "r"); W::$hook = function ($n) { global $a; if ($n === "b") { var_dump(fclose($a), is_resource($a)); } }; echo "end\n";',
    '$a = fopen("sw://a", "r"); $b = fopen("sw://b", "r"); W::$hook = function ($n) { if ($n === "b") { $GLOBALS["z"] = fopen("sw://z", "r"); echo "opened z\n"; } }; echo "end\n";',
    '$a = fopen("sw://a", "r"); $b = fopen("sw://b", "r"); W::$hook = function ($n) { if ($n === "b") { exit("exit in close\n"); } }; echo "end\n";',
];
$dir = sys_get_temp_dir() . '/phl-shutclose-' . getmypid();
@mkdir($dir);
foreach ($cases as $src) {
    file_put_contents("$dir/t.php", "<?php\n$pre\n$src\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n -d display_errors=1 -d log_errors=0 -d zend.exception_ignore_args=1 ' . escapeshellarg("$dir/t.php") . ' 2>&1', $out, $rc);
    $out = array_values(array_filter(array_map(fn($l) => preg_replace(['/ in \S+ on line (\d+)/', '/ in \S+:(\d+)$/', '/^#\d+ \S+\((\d+)\)/'], [' @$1', ' @$1', '#@$1'], str_replace(["$dir/", strtr("$dir/", '/', DIRECTORY_SEPARATOR)], '', $l)), $out), fn($l) => $l !== ''));
    echo $src, " => [", implode("|", $out), "] ", $rc, "\n";
}
unlink("$dir/t.php");
rmdir($dir);
?>
--EXPECT--
$a = fopen("sw://a", "r"); $d = opendir("sw://d"); $c = fopen("sw://c", "r"); echo "end\n"; => [end|dtor a|dtor d|dtor c|close c|closedir d|close a] 0
$a = fopen("sw://a", "r"); $b = fopen("sw://b", "r"); fclose($a); unset($b); $c = fopen("sw://c", "r"); echo "end\n"; => [close a|dtor a|close b|dtor b|end|dtor c|close c] 0
$a = fopen("sw://a", "r"); register_shutdown_function(function () { echo "shutdown\n"; }); exit("bye\n"); => [bye|shutdown|dtor a|close a] 0
$a = fopen("sw://a", "r"); function f(int $x) {} f("x"); => [Fatal error: Uncaught TypeError: f(): Argument #1 ($x) must be of type int, string given, called @10 and defined @10|Stack trace:|#@10: f()|#1 {main}|  thrown @10|dtor a|close a] 255
$a = fopen("sw://a", "r"); eval("blah blah"); => [Parse error: syntax error, unexpected identifier "blah" in t.php(10) : eval()'d code on line 1|dtor a|close a] 255
$a = fopen("sw://a", "r"); $o = new stdClass; $o->h = fopen("sw://o", "r"); echo "end\n"; => [end|close o|dtor o|dtor a|close a] 0
function g() { static $s; $s = fopen("sw://s", "r"); } g(); $a = fopen("sw://a", "r"); echo "end\n"; => [end|dtor s|dtor a|close a|close s] 0
$a = fopen("sw://a", "r"); $b = fopen("sw://b", "r"); W::$hook = function ($n) { global $a; if ($n === "b") { var_dump(fclose($a), is_resource($a)); } }; echo "end\n"; => [end|dtor a|dtor b|close b|bool(true)|bool(true)|close a] 0
$a = fopen("sw://a", "r"); $b = fopen("sw://b", "r"); W::$hook = function ($n) { if ($n === "b") { $GLOBALS["z"] = fopen("sw://z", "r"); echo "opened z\n"; } }; echo "end\n"; => [end|dtor a|dtor b|close b|opened z|close z|dtor z|close a] 0
$a = fopen("sw://a", "r"); $b = fopen("sw://b", "r"); W::$hook = function ($n) { if ($n === "b") { exit("exit in close\n"); } }; echo "end\n"; => [end|dtor a|dtor b|close b|exit in close|close a] 0
