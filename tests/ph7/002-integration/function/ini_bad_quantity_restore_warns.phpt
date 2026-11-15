--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A bad configured quantity is said again when php restores the directive
--FILE--
<?php
// php restores a directive a run changed by running its update handler on the
// configured value: at ini_restore() (where the script is) and, for one still
// changed, at the very end of the run (in Unknown on line 0).
$dir = sys_get_temp_dir() . '/phl-iniq-' . getmypid();
@mkdir($dir);
file_put_contents("$dir/t.php", <<<'PHP'
<?php
register_shutdown_function(function () { echo "shutdown function\n"; });
echo "start\n";
if ($argv[1] !== 'none') ini_set('unserialize_max_depth', '100');
if ($argv[1] === 'restore') { ini_restore('unserialize_max_depth'); echo "restored\n"; }
echo "end\n";
PHP);
foreach (['none', 'set', 'restore'] as $mode) {
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n -d display_errors=1 -d log_errors=0 -d unserialize_max_depth=abc '
        . escapeshellarg("$dir/t.php") . ' ' . $mode . ' 2>&1', $out);
    echo "== $mode\n";
    foreach ($out as $line) {
        if ($line !== '') echo preg_replace('/ in \S*t\.php on line/', ' in t.php on line', $line), "\n";
    }
}
unlink("$dir/t.php");
rmdir($dir);
?>
--EXPECT--
== none
Warning: Invalid "unserialize_max_depth" setting. Invalid quantity "abc": no valid leading digits, interpreting as "0" for backwards compatibility in Unknown on line 0
start
end
shutdown function
== set
Warning: Invalid "unserialize_max_depth" setting. Invalid quantity "abc": no valid leading digits, interpreting as "0" for backwards compatibility in Unknown on line 0
start
end
shutdown function
Warning: Invalid "unserialize_max_depth" setting. Invalid quantity "abc": no valid leading digits, interpreting as "0" for backwards compatibility in Unknown on line 0
== restore
Warning: Invalid "unserialize_max_depth" setting. Invalid quantity "abc": no valid leading digits, interpreting as "0" for backwards compatibility in Unknown on line 0
start
Warning: Invalid "unserialize_max_depth" setting. Invalid quantity "abc": no valid leading digits, interpreting as "0" for backwards compatibility in t.php on line 5
restored
end
shutdown function
