--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
proc_open(): every descriptor spec kind, its refusals, and a table of any size
--SKIPIF--
<?php if (PHP_OS == 'WINNT') { echo "skip POSIX-only behavior; not applicable on Windows"; } ?>
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
/* php walks the spec in order. A string key, or an entry that is neither an
 * array nor a stream, is a ValueError; a missing member is a ValueError naming
 * it; a kind that cannot be set up (an unknown name, a file that will not open,
 * a stream with no descriptor, a redirect to an index not seen YET) is a
 * warning and false, with $pipes left as it was. A stream entry hands the
 * child a dup of its descriptor; 'null' is /dev/null; 'socket' a socketpair
 * whose parent end reads and writes. There is no limit on how many. */
$dsMem = fopen('php://memory', 'r');
$dsDir = opendir(__DIR__);
$dsClosed = fopen('php://memory', 'r');
fclose($dsClosed);
$dsCases = [
    'string key' => ['a' => ['pipe', 'r']],
    'int entry' => [1 => 5],
    'no qualifier' => [1 => []],
    'array qualifier' => [1 => [['x']]],
    'pipe, no mode' => [1 => ['pipe']],
    'file, no name' => [1 => ['file']],
    'file, no mode' => [1 => ['file', '/dev/null']],
    'file, missing' => [1 => ['file', __DIR__ . '/no/such/dir/x', 'r']],
    'file, bad mode' => [1 => ['file', '/dev/null', 'z']],
    'file, memory' => [1 => ['file', 'php://memory', 'r']],
    'redirect, no target' => [1 => ['redirect']],
    'redirect, string' => [1 => ['redirect', '1']],
    'redirect, unknown' => [1 => ['redirect', 7]],
    'redirect, later' => [1 => ['redirect', 7], 7 => ['pipe', 'w']],
    'unknown kind' => [1 => ['bogus']],
    'context' => [1 => stream_context_create()],
    'closed' => [1 => $dsClosed],
    'memory stream' => [1 => $dsMem],
    'dir stream' => [1 => $dsDir],
];
foreach ($dsCases as $dsLabel => $dsSpec) {
    $dsPipes = 'untouched';
    try {
        $dsProc = proc_open('echo hi', $dsSpec, $dsPipes);
        echo "$dsLabel: ", var_export($dsProc, true), ' ', var_export($dsPipes, true), "\n";
    } catch (Throwable $dsErr) {
        echo "$dsLabel: ", get_class($dsErr), ': ', str_replace(__DIR__, '.', $dsErr->getMessage()), "\n";
    }
}

function ds_run(string $dsCmd, array $dsSpec) {
    $dsProc = proc_open($dsCmd, $dsSpec, $dsPipes);
    $dsOut = [];
    foreach ($dsPipes as $dsIdx => $dsPipe) {
        $dsMode = stream_get_meta_data($dsPipe)['mode'];
        $dsOut[$dsIdx] = $dsMode === 'w' ? $dsMode : $dsMode . ' ' . json_encode(stream_get_contents($dsPipe));
        fclose($dsPipe);
    }
    echo json_encode($dsOut), ' exit=', proc_close($dsProc), "\n";
}
ds_run('echo out; echo err >&2', [1 => ['pipe', 'w'], 2 => ['redirect', 1]]);
ds_run('echo sock >&3', [3 => ['socket']]);
ds_run('echo out; cat', [0 => ['null'], 1 => ['pipe', 'w']]);
ds_run('cat', [0 => ['pipe', 'a'], 1 => ['pipe', 'W']]);

$dsFile = tempnam(sys_get_temp_dir(), 'ds');
$dsHandle = fopen($dsFile, 'w');
ds_run('echo via resource', [1 => $dsHandle]);
fclose($dsHandle);
ds_run('echo via file', [1 => ['file', $dsFile, 'a']]);
echo json_encode(file_get_contents($dsFile)), "\n";
unlink($dsFile);

$dsSpec = [];
for ($dsI = 3; $dsI <= 30; $dsI++) {
    $dsSpec[$dsI] = ['pipe', 'w'];
}
$dsProc = proc_open('echo nine >&9', $dsSpec, $dsPipes);
echo count($dsPipes), ' ', json_encode(stream_get_contents($dsPipes[9])), "\n";
foreach ($dsPipes as $dsPipe) {
    fclose($dsPipe);
}
var_dump(proc_close($dsProc));

/* A cast that warns is php's zval_try_get_string(): when the handler throws on
 * "Array to string conversion" the call ends there, with nothing raised after
 * it -- in the spec and in an argv array alike. */
set_error_handler(function ($dsNo, $dsMsg) { throw new RuntimeException("handler: $dsMsg"); });
foreach ([['true', [1 => [['x']]]], ['true', [1 => ['pipe', ['w']]]], [['true', ['x'], "a\0b"], []]] as [$dsCmd, $dsSpec]) {
    $dsPipes = 'untouched';
    try {
        proc_open($dsCmd, $dsSpec, $dsPipes);
    } catch (Throwable $dsErr) {
        echo get_class($dsErr), ': ', $dsErr->getMessage(), ' ', var_export($dsPipes, true), "\n";
    }
}
?>
--EXPECTF--
string key: ValueError: proc_open(): Argument #2 ($descriptor_spec) must be an integer indexed array
int entry: ValueError: proc_open(): Argument #2 ($descriptor_spec) must only contain arrays and streams
no qualifier: ValueError: Missing handle qualifier

Warning: Array to string conversion in %s on line 37

Warning: proc_open(): Array is not a valid descriptor spec/mode in %s on line 37
array qualifier: false 'untouched'
pipe, no mode: ValueError: Missing mode parameter for 'pipe'
file, no name: ValueError: Missing file name parameter for 'file'
file, no mode: ValueError: Missing mode parameter for 'file'

Warning: proc_open(%s/no/such/dir/x): Failed to open stream: No such file or directory in %s on line 37
file, missing: false 'untouched'

Warning: proc_open(/dev/null): Failed to open stream: `z' is not a valid mode for fopen in %s on line 37
file, bad mode: false 'untouched'

Warning: proc_open(): Cannot represent a stream of type MEMORY as a File Descriptor in %s on line 37
file, memory: false 'untouched'
redirect, no target: ValueError: Missing redirection target
redirect, string: ValueError: Redirection target must be of type int, string given

Warning: proc_open(): Redirection target 7 not found in %s on line 37
redirect, unknown: false 'untouched'

Warning: proc_open(): Redirection target 7 not found in %s on line 37
redirect, later: false 'untouched'

Warning: proc_open(): bogus is not a valid descriptor spec/mode in %s on line 37
unknown kind: false 'untouched'
context: TypeError: proc_open(): supplied resource is not a valid stream resource
closed: TypeError: proc_open(): supplied resource is not a valid stream resource

Warning: proc_open(): Cannot represent a stream of type MEMORY as a File Descriptor in %s on line 37
memory stream: false 'untouched'

Warning: proc_open(): Cannot represent a stream of type dir as a File Descriptor in %s on line 37
dir stream: false 'untouched'
{"1":"r \"out\\nerr\\n\""} exit=0
{"3":"r+ \"sock\\n\""} exit=0
{"1":"r \"out\\n\""} exit=0
["w","w"] exit=0
[] exit=0
[] exit=0
"via resource\nvia file\n"
28 "nine\n"
int(0)
RuntimeException: handler: Array to string conversion 'untouched'
RuntimeException: handler: Array to string conversion 'untouched'
RuntimeException: handler: Array to string conversion 'untouched'
