--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
chmod(), chown(), chgrp(), touch() and the l- pair on a file:// path are the plain-file wrapper's stream_metadata
--SKIPIF--
<?php
/* Root may hand a file to uid 0, which is a refusal this test pins, and
   Windows has no owner or group options at all (its own test pins those). */
if (PHP_OS_FAMILY === "Windows" || !function_exists('posix_geteuid') || posix_geteuid() === 0) {
    echo "skip needs a non-root POSIX host";
}
?>
--FILE--
<?php
// A `file://` path is the plain-file wrapper's stream_metadata, not the bare
// syscall: exactly `file://` is stripped (so `file://localhost/x` is the
// relative `localhost/x`), a link is always followed, and each warning names
// the stripped path.
$d = sys_get_temp_dir() . '/phl_file_url_meta_' . getmypid();
@mkdir($d);
touch("$d/f"); symlink("$d/none", "$d/dang");
$uid = posix_geteuid(); $gid = posix_getegid();
$u = "file://$d";
set_error_handler(function ($no, $msg) use ($d) {
    if (!(error_reporting() & $no)) return true;
    echo "W: ", str_replace($d, 'D', $msg), "\n";
    return true;
});
$cases = [
    'chown own'        => fn() => chown("$u/f", $uid),
    'chown bad name'   => fn() => chown("$u/f", 'phl_no_such_user'),
    'chown root'       => fn() => chown("$u/f", 0),
    'chgrp own'        => fn() => chgrp("$u/f", $gid),
    'chgrp bad name'   => fn() => chgrp("$u/f", 'phl_no_such_group'),
    'chmod missing'    => fn() => chmod("$u/none", 0644),
    'chown missing'    => fn() => chown("$u/none", $uid),
    'lchown plain'     => fn() => lchown("$d/dang", $uid),
    'lchown url'       => fn() => lchown("$u/dang", $uid),
    'lchgrp url'       => fn() => lchgrp("$u/dang", $gid),
    'touch stamps'     => fn() => touch("$u/f", 1000000000, 1000000005),
    'stamps read'      => fn() => filemtime("$d/f") . '/' . fileatime("$d/f"),
    'touch creates'    => fn() => touch("$u/new") && file_exists("$d/new"),
    'touch no dir'     => fn() => touch("$u/nodir/x"),
    'chmod url'        => fn() => chmod("$u/f", 0600) && (fileperms("$d/f") & 0777) === 0600,
    'scheme any case'  => fn() => chmod("FiLe://$d/f", 0644),
    'localhost'        => fn() => chmod("file://localhost$d/f", 0644),
    'host is a name'   => fn() => chmod('file://f', 0644),
    'remote chown'     => fn() => chown('file://example.com/x', 1),
    'remote touch'     => fn() => touch('file://example.com/x'),
    'remote stamp'     => fn() => touch('file://example.com/x', 5),
    'no slashes'       => fn() => chmod("file:$d/f", 0644),
    'empty touch'      => fn() => touch('file://'),
    'empty chmod'      => fn() => chmod('file://', 0644),
];
foreach ($cases as $name => $f) {
    echo $name, ': ';
    try { echo var_export($f(), true), "\n"; } catch (Throwable $t) { echo get_class($t), ': ', $t->getMessage(), "\n"; }
}
restore_error_handler();
unlink("$d/dang"); unlink("$d/new"); unlink("$d/f"); rmdir($d);
--EXPECT--
chown own: true
chown bad name: W: chown(D/f): Unable to find uid for phl_no_such_user
false
chown root: W: chown(D/f): Operation failed: Operation not permitted
false
chgrp own: true
chgrp bad name: W: chgrp(D/f): Unable to find gid for phl_no_such_group
false
chmod missing: W: chmod(D/none): Operation failed: No such file or directory
false
chown missing: W: chown(D/none): Operation failed: No such file or directory
false
lchown plain: true
lchown url: W: lchown(D/dang): Operation failed: No such file or directory
false
lchgrp url: W: lchgrp(D/dang): Operation failed: No such file or directory
false
touch stamps: true
stamps read: '1000000000/1000000005'
touch creates: true
touch no dir: W: touch(D/nodir/x): Unable to create file D/nodir/x because No such file or directory
false
chmod url: true
scheme any case: true
localhost: W: chmod(localhostD/f): Operation failed: No such file or directory
false
host is a name: W: chmod(): Cannot call chmod() for a non-standard stream
false
remote chown: W: chown(): Cannot call chown() for a non-standard stream
false
remote touch: W: touch(): Remote host file access not supported, file://example.com/x
W: touch(file://example.com/x): Failed to open stream: no suitable wrapper could be found
false
remote stamp: W: touch(): Cannot call touch() for a non-standard stream
false
no slashes: W: chmod(): No such file or directory
false
empty touch: W: touch(): Unable to create file  because No such file or directory
false
empty chmod: W: chmod(): Operation failed: No such file or directory
false
