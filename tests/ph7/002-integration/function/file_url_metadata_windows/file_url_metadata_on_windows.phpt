--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
On Windows a file:// path's metadata has no owner or group option and refuses a trailing space
--SKIPIF--
<?php if (PHP_OS_FAMILY !== "Windows") echo "skip Windows only"; ?>
--FILE--
<?php
// Windows: a `file://` path still reaches the plain-file wrapper's
// stream_metadata, which has no owner or group options there (a ValueError),
// refuses a url with a trailing space before stripping it, and otherwise
// strips `file://` and names the stripped path in its warnings.
$d = str_replace('\\', '/', sys_get_temp_dir()) . '/phl_file_url_meta_' . getmypid();
@mkdir($d);
touch("$d/f");
$u = "file://$d";
set_error_handler(function ($no, $msg) use ($d) {
    if (!(error_reporting() & $no)) return true;
    echo "W: ", str_replace($d, 'D', $msg), "\n";
    return true;
});
$cases = [
    'chown id'         => fn() => chown("$u/f", 1),
    'chown name'       => fn() => chown("$u/f", 'nm'),
    'chgrp id'         => fn() => chgrp("$u/f", 1),
    'chgrp name'       => fn() => chgrp("$u/f", 'nm'),
    'chmod missing'    => fn() => chmod("$u/none", 0644),
    'chmod space'      => fn() => chmod("$u/f ", 0644),
    'touch space'      => fn() => touch("$u/f "),
    'chmod url'        => fn() => chmod("$u/f", 0644),
    'touch stamp'      => fn() => touch("$u/f", 1000000000) && filemtime("$d/f") === 1000000000,
    'touch no dir'     => fn() => touch("$u/nodir/x"),
];
foreach ($cases as $name => $f) {
    echo $name, ': ';
    try { echo var_export($f(), true), "\n"; } catch (Throwable $t) { echo get_class($t), ': ', $t->getMessage(), "\n"; }
}
restore_error_handler();
unlink("$d/f"); rmdir($d);
--EXPECT--
chown id: ValueError: Unknown option 3 for stream_metadata
chown name: ValueError: Unknown option 2 for stream_metadata
chgrp id: ValueError: Unknown option 5 for stream_metadata
chgrp name: ValueError: Unknown option 4 for stream_metadata
chmod missing: W: chmod(D/none): Operation failed: No such file or directory
false
chmod space: W: chmod(file://D/f ): No such file or directory
false
touch space: W: touch(file://D/f ): No such file or directory
false
chmod url: true
touch stamp: true
touch no dir: W: touch(D/nodir/x): Unable to create file D/nodir/x because No such file or directory
false
