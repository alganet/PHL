--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
lchown() and lchgrp() change a symbolic link's own owner and group
--SKIPIF--
<?php
/* php declares neither function on Windows, and root may hand a link to uid 0,
   which is the refusal this test pins. */
if (PHP_OS_FAMILY === "Windows" || !function_exists('posix_geteuid') || posix_geteuid() === 0) {
    echo "skip needs a non-root POSIX host";
}
?>
--FILE--
<?php
// lchown() and lchgrp() are chown() and chgrp() on the link itself: a dangling
// link answers true where chown() says ENOENT, the target keeps its owner, and
// a wrapper path is the same stream_metadata() question chown() asks.
$d = sys_get_temp_dir() . '/phl_lchown_' . getmypid();
@mkdir($d);
$f = "$d/file"; $l = "$d/link"; $dang = "$d/dangling";
touch($f); symlink($f, $l); symlink("$d/none", $dang);
$uid = posix_geteuid(); $gid = posix_getegid();
$me = posix_getpwuid($uid)['name']; $grp = posix_getgrgid($gid)['name'];
class W { public $context; static $log = [];
    function stream_metadata($p, $o, $v) { self::$log[] = "$p $o $v"; return true; } }
stream_wrapper_register('ww', 'W');
class N { public $context; }
stream_wrapper_register('nn', 'N');
$cases = [
    ['lchown', $l, $uid, 'UID'], ['lchown', $l, $me, 'USER'], ['lchown', $dang, $uid, 'UID'],
    ['chown', $dang, $uid, 'UID'], ['lchown', "$d/none", $uid, 'UID'],
    ['lchown', $l, 'phl_no_such_user'], ['lchown', $l, 0],
    ['lchgrp', $l, $gid, 'GID'], ['lchgrp', $l, $grp, 'GROUP'], ['lchgrp', $dang, $gid, 'GID'],
    ['lchgrp', "$d/none", $gid, 'GID'], ['lchgrp', $l, 'phl_no_such_group'], ['lchgrp', $l, 0],
    ['lchown', 'php://memory', 0], ['lchgrp', 'data://text/plain,x', 'x'],
    ['lchown', 'ww://a', 5], ['lchown', 'ww://b', 'nm'], ['lchgrp', 'ww://c', 6], ['lchgrp', 'ww://d', 'gn'],
    ['lchown', 'nn://e', 1], ['lchown', "file://$l", $uid], ['lchown', "a\0b", 1],
];
foreach ($cases as $c) {
    [$fn, $p, $v] = $c;
    $shown = str_replace([$d, "\0"], ['D', '\0'], $p);
    $arg = $c[3] ?? var_export($v, true);
    try { echo "$fn($shown, $arg) = ", var_export($fn($p, $v), true), "\n"; }
    catch (Throwable $t) { echo get_class($t), ': ', $t->getMessage(), "\n"; }
}
echo implode("\n", W::$log), "\n";
echo lstat($l)['uid'] === $uid && stat($l)['uid'] === $uid ? "owners kept\n" : "owners changed\n";
echo new ReflectionFunction('lchown'), new ReflectionFunction('lchgrp');
unlink($l); unlink($dang); unlink($f); rmdir($d);
--EXPECTF--
lchown(D/link, UID) = true
lchown(D/link, USER) = true
lchown(D/dangling, UID) = true
chown(D/dangling, UID) = PHP Warning:  chown(): No such file or directory in %s on line 30
false
lchown(D/none, UID) = PHP Warning:  lchown(): No such file or directory in %s on line 30
false
lchown(D/link, 'phl_no_such_user') = PHP Warning:  lchown(): Unable to find uid for phl_no_such_user in %s on line 30
false
lchown(D/link, 0) = PHP Warning:  lchown(): Operation not permitted in %s on line 30
false
lchgrp(D/link, GID) = true
lchgrp(D/link, GROUP) = true
lchgrp(D/dangling, GID) = true
lchgrp(D/none, GID) = PHP Warning:  lchgrp(): No such file or directory in %s on line 30
false
lchgrp(D/link, 'phl_no_such_group') = PHP Warning:  lchgrp(): Unable to find gid for phl_no_such_group in %s on line 30
false
lchgrp(D/link, 0) = PHP Warning:  lchgrp(): Operation not permitted in %s on line 30
false
lchown(php://memory, 0) = PHP Warning:  lchown(): Cannot call chown() for a non-standard stream in %s on line 30
false
lchgrp(data://text/plain,x, 'x') = PHP Warning:  lchgrp(): Cannot call chgrp() for a non-standard stream in %s on line 30
false
lchown(ww://a, 5) = true
lchown(ww://b, 'nm') = true
lchgrp(ww://c, 6) = true
lchgrp(ww://d, 'gn') = true
lchown(nn://e, 1) = PHP Warning:  lchown(): N::stream_metadata is not implemented! in %s on line 30
false
lchown(file://D/link, 1000) = true
lchown(a\0b, 1) = ValueError: lchown(): Argument #1 ($filename) must not contain any null bytes
ww://a 3 5
ww://b 2 nm
ww://c 5 6
ww://d 4 gn
owners kept
Function [ <internal:standard> function lchown ] {

  - Parameters [2] {
    Parameter #0 [ <required> string $filename ]
    Parameter #1 [ <required> string|int $user ]
  }
  - Return [ bool ]
}
Function [ <internal:standard> function lchgrp ] {

  - Parameters [2] {
    Parameter #0 [ <required> string $filename ]
    Parameter #1 [ <required> string|int $group ]
  }
  - Return [ bool ]
}
