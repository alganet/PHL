--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
phl interpreter options take their argument attached as php's getopt allows: -dname=value, -cfile, -rcode
--SKIPIF--
<?php
// Spawns the interpreter through popen() with single-quoted arguments: POSIX shell
// quoting that cmd.exe does not honour. The option parsing itself is platform-neutral.
if (DIRECTORY_SEPARATOR === '\\') { echo 'skip POSIX shell quoting in the subprocess harness'; }
?>
--FILE--
<?php
$bin = getenv('PHPT_TARGET_EXECUTABLE') ?: PHP_BINARY;
function attached_run($cmd) {
    $fp = popen($cmd . ' < /dev/null', 'r');
    $out = '';
    while (!feof($fp)) { $out .= fgets($fp); }
    pclose($fp);
    return trim($out);
}
$script = tempnam(sys_get_temp_dir(), 'phlopt');
file_put_contents($script, '<?php echo ini_get("precision"), "|", ini_get("session.name"), "\n";');
echo attached_run("\"$bin\" -dprecision=5 -dsession.name=ATTACHED \"$script\""), "\n";
echo attached_run("\"$bin\" -dprecision=5 -d session.name=MIXED \"$script\""), "\n";
$ini = tempnam(sys_get_temp_dir(), 'phlini');
file_put_contents($ini, "session.name = FROMFILE\n");
echo attached_run("\"$bin\" -c\"$ini\" \"$script\""), "\n";
echo attached_run("\"$bin\" '-recho \"inline\\n\";'"), "\n";
@unlink($script);
@unlink($ini);
?>
--EXPECT--
5|ATTACHED
5|MIXED
14|FROMFILE
inline
