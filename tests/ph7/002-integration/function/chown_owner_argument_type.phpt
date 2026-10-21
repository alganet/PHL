--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
chown() and its family take a string as a name and an int as an id
--SKIPIF--
<?php
/* Root may hand a file to uid 1 or 0, which are refusals this test pins, and
   Windows has no owner at all. */
if (PHP_OS_FAMILY === "Windows" || !function_exists('posix_geteuid') || posix_geteuid() === 0) {
    echo "skip needs a non-root POSIX host";
}
?>
--FILE--
<?php
// chown()'s `string|int $user` decides by TYPE: a string is a name however it
// reads ("1000" is looked up as a user called 1000), and an int is the id, cast
// as C casts it -- -1 and PHP_INT_MAX leave the owner unchanged.
$d = sys_get_temp_dir() . '/phl_owner_arg_' . getmypid();
@mkdir($d);
touch("$d/f"); symlink("$d/f", "$d/l");
$uid = posix_geteuid(); $gid = posix_getegid();
$me = posix_getpwuid($uid)['name'];
set_error_handler(function ($no, $msg) use ($d, $uid, $gid) {
    if (!(error_reporting() & $no)) return true;
    echo "W: ", str_replace([$d, "uid for $uid", "gid for $gid"], ['D', 'uid for ID', 'gid for ID'], $msg), "\n";
    return true;
});
$cases = [
    'chown name'          => fn() => chown("$d/f", $me),
    'chown id'            => fn() => chown("$d/f", $uid),
    'chown id as string'  => fn() => chown("$d/f", (string)$uid),
    'chgrp id as string'  => fn() => chgrp("$d/f", (string)$gid),
    'chown -1'            => fn() => chown("$d/f", -1),
    'chgrp -1'            => fn() => chgrp("$d/f", -1),
    'chown "0"'           => fn() => chown("$d/f", "0"),
    'chown " 1"'          => fn() => chown("$d/f", " 1"),
    'chown "1x"'          => fn() => chown("$d/f", "1x"),
    'chown ""'            => fn() => chown("$d/f", ""),
    'chown -1.0'          => fn() => chown("$d/f", -1.0),
    'chown 1e20'          => fn() => chown("$d/f", 1e20),
    'chown true'          => fn() => chown("$d/f", true),
    'chown PHP_INT_MAX'   => fn() => chown("$d/f", PHP_INT_MAX),
    'chown PHP_INT_MIN'   => fn() => chown("$d/f", PHP_INT_MIN),
    'lchown id as string' => fn() => lchown("$d/l", (string)$uid),
    'lchgrp -1'           => fn() => lchgrp("$d/l", -1),
    'file:// as string'   => fn() => chown("file://$d/f", (string)$uid),
    'file:// -1'          => fn() => chgrp("file://$d/f", -1),
];
foreach ($cases as $name => $f) {
    echo $name, ': ';
    try { echo var_export($f(), true), "\n"; } catch (Throwable $t) { echo get_class($t), ': ', $t->getMessage(), "\n"; }
}
restore_error_handler();
unlink("$d/l"); unlink("$d/f"); rmdir($d);
--EXPECT--
chown name: true
chown id: true
chown id as string: W: chown(): Unable to find uid for ID
false
chgrp id as string: W: chgrp(): Unable to find gid for ID
false
chown -1: true
chgrp -1: true
chown "0": W: chown(): Unable to find uid for 0
false
chown " 1": W: chown(): Unable to find uid for  1
false
chown "1x": W: chown(): Unable to find uid for 1x
false
chown "": W: chown(): Unable to find uid for 
false
chown -1.0: true
chown 1e20: W: chown(): Unable to find uid for 1.0E+20
false
chown true: W: chown(): Operation not permitted
false
chown PHP_INT_MAX: true
chown PHP_INT_MIN: W: chown(): Operation not permitted
false
lchown id as string: W: lchown(): Unable to find uid for ID
false
lchgrp -1: true
file:// as string: W: chown(D/f): Unable to find uid for ID
false
file:// -1: true
