--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A call through a callee expression php does not fold is a dynamic call
--FILE--
<?php
const NAME = 'extract';

function probe(string $label, callable $call) {
    try {
        $call();
        echo $label, ": direct\n";
    } catch (Error $e) {
        echo $label, ': ', $e->getMessage(), "\n";
    }
}

probe('literal', function () { ('extract')(['a' => 1]); });
probe('concatenated literals', function () { ('ext' . 'ract')(['a' => 1]); });
probe('literal and chr()', function () { ('extrac' . chr(116))(['a' => 1]); });
probe('cast', function () { ((string) 'extract')(['a' => 1]); });
probe('ternary', function () { (true ? 'extract' : 'none')(['a' => 1]); });
probe('coalesce', function () { ('extract' ?? 'none')(['a' => 1]); });
probe('constant', function () { (NAME)(['a' => 1]); });
probe('call result', function () { (strval('compact'))('a'); });
probe('literal and call', function () { ('extrac' . strval('t'))(['a' => 1]); });

function shown() {
    echo implode(' < ', array_map(fn($f) => $f['function'], (new Exception)->getTrace())), "\n";
}
// a forward php could not fold keeps call_user_func()'s own frame
((string) 'call_user_func')('shown');
('call_user_func')('shown');
?>
--EXPECT--
literal: direct
concatenated literals: direct
literal and chr(): direct
cast: Cannot call extract() dynamically
ternary: Cannot call extract() dynamically
coalesce: Cannot call extract() dynamically
constant: Cannot call extract() dynamically
call result: Cannot call compact() dynamically
literal and call: Cannot call extract() dynamically
shown < call_user_func
shown
