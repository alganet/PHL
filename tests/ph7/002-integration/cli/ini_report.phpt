--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
--ini names the configuration files, --ini=diff the directives off their default
--DESCRIPTION--
php's CLI reports the php.ini it read (and the directory it would scan) under
--ini, and under --ini=diff every directive whose startup value is not its
built-in default, sorted by name -- the CLI's own overrides included. Neither
runs a script. The first line is the build's compiled search directory, which
is installation-specific (empty here: PHL searches none), so it is shown
normalized. Any other --ini argument is refused on standard output.
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-ini-report-' . getmypid();
@mkdir($dir);
$dir = realpath($dir);
file_put_contents("$dir/p.ini", "precision=5\n");
file_put_contents("$dir/s.php", '<?php echo "ran\n";');
$bin = escapeshellarg(PHP_BINARY);
foreach ([
    '-n --ini',
    '-n -c ' . escapeshellarg("$dir/p.ini") . ' --ini',
    '-n --ini=diff',
    '-n -d precision=10 -d serialize_precision=5 -d foo.bar=1 --ini=diff',
    '-n -c ' . escapeshellarg("$dir/p.ini") . ' --ini=diff',
    '-n --ini=bogus',
] as $opts) {
    echo "== ", str_replace(escapeshellarg("$dir/p.ini"), 'p.ini', $opts), "\n";
    exec("$bin $opts " . escapeshellarg("$dir/s.php") . ' 2>&1', $out, $rc);
    foreach ($out as $line) {
        $line = preg_replace('~^(Configuration File \(php\.ini\) Path: )".*"$~', '$1"<path>"', $line);
        /* (a Windows path comes back with either separator) */
        echo str_replace(strtr($dir, '\\', '/'), '<dir>', strtr($line, '\\', '/')), "\n";
    }
    echo "exit $rc\n";
    $out = [];
}
unlink("$dir/p.ini");
unlink("$dir/s.php");
rmdir($dir);
?>
--EXPECT--
== -n --ini
Configuration File (php.ini) Path: "<path>"
Loaded Configuration File:         (none)
Scan for additional .ini files in: (none)
Additional .ini files parsed:      (none)
exit 0
== -n -c p.ini --ini
Configuration File (php.ini) Path: "<path>"
Loaded Configuration File:         "<dir>/p.ini"
Scan for additional .ini files in: (none)
Additional .ini files parsed:      (none)
exit 0
== -n --ini=diff
Non-default INI settings:
html_errors: "1" -> "0"
implicit_flush: "0" -> "1"
max_execution_time: "30" -> "0"
exit 0
== -n -d precision=10 -d serialize_precision=5 -d foo.bar=1 --ini=diff
Non-default INI settings:
html_errors: "1" -> "0"
implicit_flush: "0" -> "1"
max_execution_time: "30" -> "0"
precision: "14" -> "10"
serialize_precision: "-1" -> "5"
exit 0
== -n -c p.ini --ini=diff
Non-default INI settings:
html_errors: "1" -> "0"
implicit_flush: "0" -> "1"
max_execution_time: "30" -> "0"
precision: "14" -> "5"
exit 0
== -n --ini=bogus
Unknown argument for --ini
exit 1