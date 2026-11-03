--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
proc_open(): an argv array is validated element by element, and a program that cannot run answers false
--SKIPIF--
<?php if (PHP_OS == 'WINNT') { echo "skip POSIX-only behavior; not applicable on Windows"; } ?>
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
/* An array command is exec'd directly, with no shell. php refuses an empty
 * array, a NUL inside any element (naming its 1-based position) and an empty
 * program name, casting each element as it goes -- an array element is the
 * usual "Array to string" warning, an object without __toString an Error. And
 * because php spawns the program itself, it learns when the exec fails: a
 * warning naming errno, false, and $pipes left untouched. A string command
 * goes through sh, which runs fine and only reports the missing program. */
$paDesc = [0 => ['pipe', 'r'], 1 => ['pipe', 'w'], 2 => ['pipe', 'w']];
$paCases = [[], ["true\0x"], ['true', "a\0b"], ['', 'x'], [null], [new stdClass],
            ['true', 3], ['true', null], ['true', 'ok']];
foreach ($paCases as $paCmd) {
    try {
        $paProc = proc_open($paCmd, $paDesc, $paPipes);
        echo json_encode($paCmd), ' ', $paProc === false ? 'false' : get_debug_type($paProc), "\n";
        if ($paProc) {
            foreach ($paPipes as $paPipe) { fclose($paPipe); }
            proc_close($paProc);
        }
    } catch (Throwable $paErr) {
        echo json_encode($paCmd), ' ', get_class($paErr), ': ', $paErr->getMessage(), "\n";
    }
}

$paPipes = 'untouched';
var_dump(proc_open(['no-such-program-proc-open-argv'], $paDesc, $paPipes), $paPipes);

$paFile = tempnam(sys_get_temp_dir(), 'pa');
chmod($paFile, 0644);
var_dump(proc_open([$paFile], $paDesc, $paPipes), $paPipes);
unlink($paFile);

$paProc = proc_open('no-such-program-proc-open-argv 2>/dev/null', $paDesc, $paPipes);
echo get_debug_type($paProc), ' ', count($paPipes), "\n";
foreach ($paPipes as $paPipe) { fclose($paPipe); }
var_dump(proc_close($paProc));
?>
--EXPECTF--
[] ValueError: proc_open(): Argument #1 ($command) must not be empty
["true\u0000x"] ValueError: Command array element 1 contains a null byte
["true","a\u0000b"] ValueError: Command array element 2 contains a null byte
["","x"] ValueError: First element must contain a non-empty program name
[null] ValueError: First element must contain a non-empty program name
[{}] Error: Object of class stdClass could not be converted to string
["true",3] resource (process)
["true",null] resource (process)
["true","ok"] resource (process)

Warning: proc_open(): posix_spawn() failed: No such file or directory in %s on line 26
bool(false)
string(9) "untouched"

Warning: proc_open(): posix_spawn() failed: Permission denied in %s on line 30
bool(false)
string(9) "untouched"
resource (process) 3
int(127)
