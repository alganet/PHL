--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A fixed-width encoding is sliced by bytes: mb_substr() takes index times width clamped to the string (a trailing partial unit is reachable), mb_str_split() chunks bytes, and mb_strcut() rounds both its start and its length down to a unit
--SKIPIF--
<?php if (!extension_loaded('mbstring')) die('skip mbstring required'); ?>
--FILE--
<?php
$cases = ["\x00", "\x00\x41\x00", "\x00\x41\x00\x42", "\x00\x41\x00\x42\x00"];
$args = [[1,null],[2,null],[-1,null],[-5,null],[0,1],[1,1],[2,1],[0,-1],[1,-1],[0,0],[1,100],[0,PHP_INT_MAX]];
foreach ($cases as $c) {
  echo bin2hex($c), " (", mb_strlen($c, 'UCS-2BE'), "):";
  foreach ($args as [$f,$l]) echo " ", bin2hex(mb_substr($c,$f,$l,'UCS-2BE')), ";";
  echo "\n  cut:";
  foreach ($args as [$f,$l]) echo " ", bin2hex(mb_strcut($c,$f,$l,'UCS-2BE')), ";";
  echo "\n  split:";
  foreach ([1,2] as $n) echo " ", json_encode(array_map('bin2hex', mb_str_split($c,$n,'UCS-2BE')));
  echo "\n";
}
--EXPECT--
00 (0): ; ; 00; 00; 00; ; ; ; ; ; ; 00;
  cut: ; ; ; ; ; ; ; ; ; ; ; ;
  split: ["00"] ["00"]
004100 (1): 00; ; 004100; 004100; 0041; 00; ; ; ; ; 00; 004100;
  cut: 0041; ; ; 0041; ; ; ; 0041; ; ; 0041; 0041;
  split: ["0041","00"] ["004100"]
00410042 (2): 0042; ; 0042; 00410042; 0041; 0042; ; 0041; ; ; 0042; 00410042;
  cut: 00410042; 0042; 0042; 00410042; ; ; ; 0041; 0041; ; 00410042; 00410042;
  split: ["0041","0042"] ["00410042"]
0041004200 (2): 004200; 00; 004200; 0041004200; 0041; 0042; 00; 0041; ; ; 004200; 0041004200;
  cut: 00410042; 0042; ; 00410042; ; ; ; 00410042; 0041; ; 00410042; 00410042;
  split: ["0041","0042","00"] ["00410042","00"]
