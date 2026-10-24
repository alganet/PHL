--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
strtok() keeps php's state: NUL bytes are characters, an empty token set splits nothing, and running out while skipping delimiters ends the tokenization
--FILE--
<?php
/* strtok() as php runs it: NUL bytes are ordinary characters, an empty token
 * set splits nothing, the end of the string answers false but keeps the
 * string, and a call that runs out of string while SKIPPING delimiters ends
 * the tokenization -- the next one-argument call warns. */
set_error_handler(function ($n, $s) { echo "  warning: $s\n"; return true; });
function stkRun($s, ...$toks) {
    echo json_encode([$s, $toks]), "\n";
    $r = [strtok($s, array_shift($toks))];
    foreach ($toks as $t) {
        $r[] = strtok($t);
    }
    echo '  ', json_encode($r), "\n";
}
stkRun("a,b,,c", ',', ',', ',', ',', ',');
stkRun("a\0b\0c", "\0", "\0", "\0");
stkRun("ab\0cd", '', '');
stkRun("a, ;b;c", ', ', ';', ';', ';');
stkRun(' ', ' ', ' ');
stkRun('x', ',', ',', ',');
stkRun('', ',', ',');
echo json_encode(strtok("one two", " ")), json_encode(strtok(" ")), json_encode(strtok(" ")), json_encode(strtok(" ")), "\n";
restore_error_handler();
?>
--EXPECT--
["a,b,,c",[",",",",",",",",","]]
  ["a","b","c",false,false]
["a\u0000b\u0000c",["\u0000","\u0000","\u0000"]]
  ["a","b","c"]
["ab\u0000cd",["",""]]
  ["ab\u0000cd",false]
["a, ;b;c",[", ",";",";",";"]]
  ["a"," ","b","c"]
[" ",[" "," "]]
  warning: strtok(): Both arguments must be provided when starting tokenization
  [false,false]
["x",[",",",",","]]
  ["x",false,false]
["",[",",","]]
  [false,false]
"one""two"falsefalse
