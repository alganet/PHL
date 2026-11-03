--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
file_put_contents(): $data is read, joined or cast only once the context is taken and the target is open
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
/* php screens a stream $data first, then resolves the context, checks the
 * lock, opens the target -- and only then copies the stream, joins the array
 * or casts the value. So a refused context or a target that will not open
 * leaves a stream source unread and a __toString() uncalled, and an element's
 * "Array to string" warning never comes. This engine did all of that first. */
class DrcSource {
    public $context;
    private $drcLeft = 1;
    function stream_open($path, $mode, $options, &$opened_path) { return true; }
    function stream_read($count) { echo "  stream_read\n"; return $this->drcLeft-- > 0 ? "abc" : ""; }
    function stream_eof() { return $this->drcLeft < 0; }
}
class DrcValue {
    function __toString(): string { echo "  __toString\n"; return "v"; }
}
stream_wrapper_register('drcsrc', 'DrcSource');
$drcTarget = sys_get_temp_dir() . '/phl_drc_' . getmypid();
$drcMissing = sys_get_temp_dir() . '/phl_drc_no_such_dir_' . getmypid() . '/x';
$drcNotContext = fopen('php://memory', 'r');
$drcCases = [
    'stream, refused context' => fn() => file_put_contents($drcTarget, fopen('drcsrc://', 'r'), 0, $drcNotContext),
    'stream, target will not open' => fn() => @file_put_contents($drcMissing, fopen('drcsrc://', 'r')),
    'array, target will not open' => fn() => @file_put_contents($drcMissing, ['a', ['x']]),
    'object, target will not open' => fn() => @file_put_contents($drcMissing, new DrcValue),
    'object, no such wrapper' => fn() => @file_put_contents('drcnowrap://x', new DrcValue),
    'object, lock on a url' => fn() => file_put_contents('drcsrc://x', new DrcValue, LOCK_EX),
    'stream' => fn() => file_put_contents($drcTarget, fopen('drcsrc://', 'r')),
    'array' => fn() => file_put_contents($drcTarget, ['a', ['x'], new DrcValue]),
];
foreach ($drcCases as $drcLabel => $drcCall) {
    echo "$drcLabel\n";
    try {
        var_dump($drcCall());
    } catch (Throwable $drcErr) {
        echo get_class($drcErr), ': ', $drcErr->getMessage(), "\n";
    }
}
echo file_get_contents($drcTarget), "\n";
unlink($drcTarget);
?>
--EXPECTF--
stream, refused context
TypeError: file_put_contents(): supplied resource is not a valid Stream-Context resource
stream, target will not open
bool(false)
array, target will not open
bool(false)
object, target will not open
bool(false)
object, no such wrapper
bool(false)
object, lock on a url

Warning: file_put_contents(): Exclusive locks may only be set for regular files in %s on line 27
bool(false)
stream
  stream_read
  stream_read
int(3)
array

Warning: Array to string conversion in %s on line 29
  __toString
int(7)
aArrayv
