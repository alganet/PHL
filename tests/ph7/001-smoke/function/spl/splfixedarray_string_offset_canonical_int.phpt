--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
SplFixedArray takes a string offset only in the integer form an array key folds to
--FILE--
<?php
$fxt_a = new SplFixedArray(3);
foreach (['1', '-1', '0', '01', '00', '-0', '1e0', ' 1', '1 ', '1.0', '+1', 'a', '', '9223372036854775808'] as $fxt_k) {
    $fxt_o = json_encode($fxt_k) . ':';
    foreach ([
        'get' => fn() => $fxt_a[$fxt_k],
        'isset' => fn() => isset($fxt_a[$fxt_k]),
        'set' => function () use ($fxt_a, $fxt_k) { $fxt_a[$fxt_k] = 1; return 'ok'; },
        'unset' => function () use ($fxt_a, $fxt_k) { unset($fxt_a[$fxt_k]); return 'ok'; },
        'offsetExists' => fn() => $fxt_a->offsetExists($fxt_k),
    ] as $fxt_n => $fxt_f) {
        try {
            $fxt_o .= " $fxt_n=" . json_encode($fxt_f());
        } catch (Throwable $e) {
            $fxt_o .= " $fxt_n!" . get_class($e) . ': ' . $e->getMessage();
        }
    }
    echo $fxt_o, "\n";
}
--EXPECT--
"1": get=null isset=false set="ok" unset="ok" offsetExists=false
"-1": get!OutOfBoundsException: Index invalid or out of range isset=false set!OutOfBoundsException: Index invalid or out of range unset!OutOfBoundsException: Index invalid or out of range offsetExists=false
"0": get=null isset=false set="ok" unset="ok" offsetExists=false
"01": get!TypeError: Cannot access offset of type string on SplFixedArray isset!TypeError: Cannot access offset of type string on SplFixedArray set!TypeError: Cannot access offset of type string on SplFixedArray unset!TypeError: Cannot access offset of type string on SplFixedArray offsetExists!TypeError: Cannot access offset of type string on SplFixedArray
"00": get!TypeError: Cannot access offset of type string on SplFixedArray isset!TypeError: Cannot access offset of type string on SplFixedArray set!TypeError: Cannot access offset of type string on SplFixedArray unset!TypeError: Cannot access offset of type string on SplFixedArray offsetExists!TypeError: Cannot access offset of type string on SplFixedArray
"-0": get!TypeError: Cannot access offset of type string on SplFixedArray isset!TypeError: Cannot access offset of type string on SplFixedArray set!TypeError: Cannot access offset of type string on SplFixedArray unset!TypeError: Cannot access offset of type string on SplFixedArray offsetExists!TypeError: Cannot access offset of type string on SplFixedArray
"1e0": get!TypeError: Cannot access offset of type string on SplFixedArray isset!TypeError: Cannot access offset of type string on SplFixedArray set!TypeError: Cannot access offset of type string on SplFixedArray unset!TypeError: Cannot access offset of type string on SplFixedArray offsetExists!TypeError: Cannot access offset of type string on SplFixedArray
" 1": get!TypeError: Cannot access offset of type string on SplFixedArray isset!TypeError: Cannot access offset of type string on SplFixedArray set!TypeError: Cannot access offset of type string on SplFixedArray unset!TypeError: Cannot access offset of type string on SplFixedArray offsetExists!TypeError: Cannot access offset of type string on SplFixedArray
"1 ": get!TypeError: Cannot access offset of type string on SplFixedArray isset!TypeError: Cannot access offset of type string on SplFixedArray set!TypeError: Cannot access offset of type string on SplFixedArray unset!TypeError: Cannot access offset of type string on SplFixedArray offsetExists!TypeError: Cannot access offset of type string on SplFixedArray
"1.0": get!TypeError: Cannot access offset of type string on SplFixedArray isset!TypeError: Cannot access offset of type string on SplFixedArray set!TypeError: Cannot access offset of type string on SplFixedArray unset!TypeError: Cannot access offset of type string on SplFixedArray offsetExists!TypeError: Cannot access offset of type string on SplFixedArray
"+1": get!TypeError: Cannot access offset of type string on SplFixedArray isset!TypeError: Cannot access offset of type string on SplFixedArray set!TypeError: Cannot access offset of type string on SplFixedArray unset!TypeError: Cannot access offset of type string on SplFixedArray offsetExists!TypeError: Cannot access offset of type string on SplFixedArray
"a": get!TypeError: Cannot access offset of type string on SplFixedArray isset!TypeError: Cannot access offset of type string on SplFixedArray set!TypeError: Cannot access offset of type string on SplFixedArray unset!TypeError: Cannot access offset of type string on SplFixedArray offsetExists!TypeError: Cannot access offset of type string on SplFixedArray
"": get!TypeError: Cannot access offset of type string on SplFixedArray isset!TypeError: Cannot access offset of type string on SplFixedArray set!TypeError: Cannot access offset of type string on SplFixedArray unset!TypeError: Cannot access offset of type string on SplFixedArray offsetExists!TypeError: Cannot access offset of type string on SplFixedArray
"9223372036854775808": get!TypeError: Cannot access offset of type string on SplFixedArray isset!TypeError: Cannot access offset of type string on SplFixedArray set!TypeError: Cannot access offset of type string on SplFixedArray unset!TypeError: Cannot access offset of type string on SplFixedArray offsetExists!TypeError: Cannot access offset of type string on SplFixedArray
