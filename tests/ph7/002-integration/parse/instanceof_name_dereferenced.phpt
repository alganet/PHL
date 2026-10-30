--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A class name after instanceof cannot be dereferenced
--FILE--
<?php
$cases = [
    '$z = $x instanceof A -> b ;',
    '$z = $x instanceof A ?-> b ;',
    '$z = $x instanceof \\N\\A [ 0 ] ;',
    '$z = $x instanceof static -> b ;',
    '$z = $x instanceof ( A ) -> b ;',
    '$z = $x instanceof ( "A" ) [ 0 ] ;',
    '$z = $x instanceof A -> b = 1 ;',
    '$o = new stdClass; $o->c = "stdClass"; $a = ["stdClass"]; class K { static $c = "stdClass"; } var_dump($o instanceof $o->c, $o instanceof $a[0], $o instanceof K::$c, $o instanceof ("std" . "Class"), $o instanceof stdClass);',
];
$dir = sys_get_temp_dir() . '/phl-instderef-' . getmypid();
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
$z = $x instanceof A -> b ; => [Parse error: syntax error, unexpected token "->" @2] 255
$z = $x instanceof A ?-> b ; => [Parse error: syntax error, unexpected token "?->" @2] 255
$z = $x instanceof \N\A [ 0 ] ; => [Parse error: syntax error, unexpected token "[" @2] 255
$z = $x instanceof static -> b ; => [Parse error: syntax error, unexpected token "->" @2] 255
$z = $x instanceof ( A ) -> b ; => [Parse error: syntax error, unexpected token "->" @2] 255
$z = $x instanceof ( "A" ) [ 0 ] ; => [Parse error: syntax error, unexpected token "[" @2] 255
$z = $x instanceof A -> b = 1 ; => [Parse error: syntax error, unexpected token "->" @2] 255
$o = new stdClass; $o->c = "stdClass"; $a = ["stdClass"]; class K { static $c = "stdClass"; } var_dump($o instanceof $o->c, $o instanceof $a[0], $o instanceof K::$c, $o instanceof ("std" . "Class"), $o instanceof stdClass); => [bool(true)|bool(true)|bool(true)|bool(true)|bool(true)] 0
