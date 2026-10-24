--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
open_basedir at run time: set from nothing, then only tightened (ini_restore() included), ini_get() answers what was written while the warning names the list expanded, error_log is screened, and an include_path candidate is judged under the name it resolved to
--FILE--
<?php
$D = __DIR__ . '/open_basedir_ini.d';
@mkdir($D); @mkdir("$D/in"); @mkdir("$D/in/sub"); @mkdir("$D/out");
file_put_contents("$D/out/f", "<?php return 'outside';\n");
$N = str_replace('\\', '/', $D);
$norm = fn($s) => str_replace($N, 'D', str_replace('\\', '/', (string)$s));
set_error_handler(function ($n, $s) use ($norm) {
    $s = preg_replace("/\\(include_path='[^']*'\\)/", "(include_path=...)", $s);
    echo "  W: ", $norm($s), "\n";
    return true;
});
echo "-- unset by default, and set at run time from nothing\n";
var_dump(ini_get('open_basedir'));
var_dump(ini_set('open_basedir', ''));
var_dump(ini_set('open_basedir', "$D/in/../in"));
echo "ini_get answers what was written: ", $norm(ini_get('open_basedir')), "\n";
echo "-- a script may only tighten it\n";
var_dump(ini_set('open_basedir', $D));
var_dump(ini_set('open_basedir', '') );
var_dump($norm(ini_set('open_basedir', "$D/in/sub/")));
echo "now: ", $norm(ini_get('open_basedir')), "\n";
ini_restore('open_basedir');
echo "after ini_restore: ", $norm(ini_get('open_basedir')), "\n";
echo "-- the warning names the list as stored, expanded\n";
var_dump(file_exists("$D/in/x"));
echo "-- error_log may not be pointed outside\n";
var_dump(ini_set('error_log', "$D/out/log"));
var_dump($norm(ini_set('error_log', "$D/in/sub/log")));
echo "-- include_path: an outside candidate that EXISTS is refused under its resolved name\n";
set_include_path("$D/out");
var_dump(include 'f');
var_dump(fopen('f', 'r', true));
echo "-- one that does not exist is passed over\n";
var_dump(@fopen('nope', 'r', true));
--CLEAN--
<?php
$D = __DIR__ . "/open_basedir_ini.d";
$w = function ($p) use (&$w) { if (is_dir($p) && !is_link($p)) { foreach (scandir($p) as $e) { if ($e !== "." && $e !== "..") { $w("$p/$e"); } } rmdir($p); } elseif (file_exists($p) || is_link($p)) { unlink($p); } };
$w($D);
--EXPECT--
-- unset by default, and set at run time from nothing
string(0) ""
bool(false)
string(0) ""
ini_get answers what was written: D/in/../in
-- a script may only tighten it
bool(false)
bool(false)
string(10) "D/in/../in"
now: D/in/sub/
after ini_restore: D/in/sub/
-- the warning names the list as stored, expanded
  W: file_exists(): open_basedir restriction in effect. File(D/in/x) is not within the allowed path(s): (D/in/sub/)
bool(false)
-- error_log may not be pointed outside
  W: ini_set(): open_basedir restriction in effect. File(D/out/log) is not within the allowed path(s): (D/in/sub/)
bool(false)
string(0) ""
-- include_path: an outside candidate that EXISTS is refused under its resolved name
  W: include(): open_basedir restriction in effect. File(D/out/f) is not within the allowed path(s): (D/in/sub/)
  W: include(D/out/f): Failed to open stream: Operation not permitted
  W: include(): Failed opening 'f' for inclusion (include_path=...)
bool(false)
  W: fopen(): open_basedir restriction in effect. File(D/out/f) is not within the allowed path(s): (D/in/sub/)
  W: fopen(D/out/f): Failed to open stream: Operation not permitted
bool(false)
-- one that does not exist is passed over
  W: fopen(): open_basedir restriction in effect. File(nope) is not within the allowed path(s): (D/in/sub/)
  W: fopen(nope): Failed to open stream: Operation not permitted
bool(false)
