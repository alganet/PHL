--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
tmpfile() makes php's file in the temporary directory, and closing the stream deletes it
--DESCRIPTION--
php's tmpfile() creates "php" plus 13 base-32 characters plus mkstemp's six
in sys_get_temp_dir(), mode 0600 (on Windows GetTempFileName's
"php<hex>.tmp"), opens it "r+b", and deletes it when the stream closes:
an fclose(), the last holder letting go, or the end of the script. PHL's
was PHP code that made a "PH7" file, opened it twice and never deleted it.
--FILE--
<?php
$t = tmpfile();
$u = stream_get_meta_data($t)['uri'];
$win = PHP_OS_FAMILY === 'Windows';
echo "name: ", preg_match($win ? '~^php[0-9A-F]+\.tmp$~i' : '~^php[0-9a-v]{13}[A-Za-z0-9]{6}$~', basename($u)), "\n";
// php names it under the directory's REAL path (an 8.3 short name expands).
echo "dir: ", var_export(realpath(dirname($u)) === realpath(sys_get_temp_dir()), true), "\n";
echo "exists: ", var_export(is_file($u), true), "\n";
echo "private: ", var_export($win || (fstat($t)['mode'] & 0777) === 0600, true), "\n";
fwrite($t, "abc");
rewind($t);
var_dump(fread($t, 10));
var_dump(get_resource_type($t), stream_get_meta_data($t)['mode'], stream_get_meta_data($t)['wrapper_type']);
try {
    tmpfile(1);
} catch (ArgumentCountError $e) {
    echo $e->getMessage(), "\n";
}
// Each call is a file of its own.
$t2 = tmpfile();
echo "distinct: ", var_export(stream_get_meta_data($t2)['uri'] !== $u, true), "\n";

$x = tmpfile();
$ux = stream_get_meta_data($x)['uri'];
fclose($x);
echo "fclose deletes: ", var_export(!file_exists($ux), true), "\n";

$y = tmpfile();
$uy = stream_get_meta_data($y)['uri'];
$y = null;
echo "last holder deletes: ", var_export(!file_exists($uy), true), "\n";

// The end of the script comes after the shutdown functions and destructors.
class Holder {
    public $t;
    function __destruct() {
        echo "destructor: ", var_export(file_exists(stream_get_meta_data($this->t)['uri']), true), "\n";
    }
}
$h = new Holder;
$h->t = tmpfile();
register_shutdown_function(function () use ($t) {
    echo "shutdown: ", var_export(file_exists(stream_get_meta_data($t)['uri']), true), "\n";
});
?>
--EXPECT--
name: 1
dir: true
exists: true
private: true
string(3) "abc"
string(6) "stream"
string(3) "r+b"
string(9) "plainfile"
tmpfile() expects exactly 0 arguments, 1 given
distinct: true
fclose deletes: true
last holder deletes: true
shutdown: true
destructor: true
