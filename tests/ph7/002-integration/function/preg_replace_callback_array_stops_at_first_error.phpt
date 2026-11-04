--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
preg_replace_callback_array stops at the first error a pass raises
--FILE--
<?php
// preg_replace_callback_array() stops at the first error a pass raises: an
// element of the subject that cannot be a string is the one Error, and the
// later patterns -- an invalid callback among them -- are never screened, so
// nothing surfaces after the catch.
class Relay { public function __call($n, $a) { echo "  relay $n\n"; return '[' . $a[0][0] . ']'; } }
$relay = [new Relay, 'mark'];
$plain = function ($m) { echo "  plain {$m[0]}\n"; return strtoupper($m[0]); };
$cases = [
    'object subject element' => [['/a/' => $relay, '/b/' => new stdClass], [new stdClass]],
    'second element bad' => [['/a/' => $plain, '/b/' => 'not callable'], ['a', new stdClass, 'b']],
    'invalid callback' => [['/a/' => $relay, '/b/' => new stdClass], 'ab'],
    'object subject' => [['/a/' => $relay, '/b/' => new stdClass], new stdClass],
    'all valid' => [['/a/' => $relay, '/b/' => $plain], ['ab', 'ba']],
];
foreach ($cases as $name => [$patterns, $subject]) {
    echo "$name:\n";
    try {
        var_dump(preg_replace_callback_array($patterns, $subject));
    } catch (Throwable $e) {
        echo '  ', get_class($e), ': ', $e->getMessage(), "\n";
    }
}
echo "end\n";
--EXPECT--
object subject element:
  Error: Object of class stdClass could not be converted to string
second element bad:
  plain a
  Error: Object of class stdClass could not be converted to string
invalid callback:
  relay mark
  TypeError: preg_replace_callback_array(): Argument #1 ($pattern) must contain only valid callbacks
object subject:
  TypeError: preg_replace_callback_array(): Argument #2 ($subject) must be of type array|string, stdClass given
all valid:
  relay mark
  relay mark
  plain b
  plain b
array(2) {
  [0]=>
  string(4) "[a]B"
  [1]=>
  string(4) "B[a]"
}
end
