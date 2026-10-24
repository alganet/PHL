--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
sprintf() reads a '*' width or precision from an int argument, and a precision of -1 is the %g family's shortest form
--FILE--
<?php
/* A '*' width or precision is read from an argument: the next one, or the one
 * `*N$` names. It must be an int (2.0 and "5" are refused), a width 0 or more,
 * a precision -1 or more; and -1 -- the shortest form that round-trips -- is
 * for %g, %G, %h and %H only. */
function spsF($f, ...$a) {
    echo json_encode($f), ' ', json_encode($a), "\n";
    try {
        $r = sprintf($f, ...$a);
        echo '  = ', json_encode($r), "\n";
    } catch (Throwable $e) {
        echo '  ', get_class($e), ': ', $e->getMessage(), "\n";
    }
}
spsF('[%*d]', 5, 3);
spsF('[%-*d]', 5, 3);
spsF('[%0*d]', 5, -3);
spsF('[%.*f]', 2, M_PI);
spsF('[%*.*f]', 8, 2, M_PI);
spsF('[%1$*2$d]', 3, 6);
spsF('[%3$*1$.*2$f]', 9, 3, M_PI);
spsF('[%.*s]', 3, 'abcdef');
spsF('[%*s|%s]', 4, 'a', 'b');
foreach ([0.1 + 0.2, 1/3, 1e22, 1e-7, 100.0, -2.5, 1.5e300] as $spsV) {
    spsF('[%.*g|%.*G|%+.*h|%012.*H]', -1, $spsV, -1, $spsV, -1, $spsV, -1, $spsV);
}
spsF('[%.*f]', -1, 1.5);
spsF('[%.*s]', -1, 'abc');
spsF('[%.*]', -1);
spsF('[%*d]', -1, 3);
spsF('[%*d]', 2147483648, 3);
spsF('[%.*f]', -2, 1.5);
spsF('[%*d]', 2.0, 3);
spsF('[%*d]', '5', 3);
spsF('[%.*f]', true, 1.5);
spsF('[%*0$d]', 1, 2);
spsF('[%*d]', 5);
spsF('[%*3$d]', 5);
echo json_encode(vsprintf('[%*s]', [3, 'x'])), "\n";
try { vsprintf('[%*s]', [3]); } catch (ValueError $e) { echo $e->getMessage(), "\n"; }
?>
--EXPECT--
"[%*d]" [5,3]
  = "[    3]"
"[%-*d]" [5,3]
  = "[3    ]"
"[%0*d]" [5,-3]
  = "[-0003]"
"[%.*f]" [2,3.141592653589793]
  = "[3.14]"
"[%*.*f]" [8,2,3.141592653589793]
  = "[    3.14]"
"[%1$*2$d]" [3,6]
  = "[     3]"
"[%3$*1$.*2$f]" [9,3,3.141592653589793]
  = "[    3.142]"
"[%.*s]" [3,"abcdef"]
  = "[abc]"
"[%*s|%s]" [4,"a","b"]
  = "[   a|b]"
"[%.*g|%.*G|%+.*h|%012.*H]" [-1,0.30000000000000004,-1,0.30000000000000004,-1,0.30000000000000004,-1,0.30000000000000004]
  = "[0.30000000000000004|0.30000000000000004|+0.30000000000000004|0.30000000000000004]"
"[%.*g|%.*G|%+.*h|%012.*H]" [-1,0.3333333333333333,-1,0.3333333333333333,-1,0.3333333333333333,-1,0.3333333333333333]
  = "[0.3333333333333333|0.3333333333333333|+0.3333333333333333|0.3333333333333333]"
"[%.*g|%.*G|%+.*h|%012.*H]" [-1,1.0e+22,-1,1.0e+22,-1,1.0e+22,-1,1.0e+22]
  = "[1.0e+22|1.0E+22|+1.0e+22|000001.0E+22]"
"[%.*g|%.*G|%+.*h|%012.*H]" [-1,1.0e-7,-1,1.0e-7,-1,1.0e-7,-1,1.0e-7]
  = "[1.0e-7|1.0E-7|+1.0e-7|0000001.0E-7]"
"[%.*g|%.*G|%+.*h|%012.*H]" [-1,100,-1,100,-1,100,-1,100]
  = "[100|100|+100|000000000100]"
"[%.*g|%.*G|%+.*h|%012.*H]" [-1,-2.5,-1,-2.5,-1,-2.5,-1,-2.5]
  = "[-2.5|-2.5|-2.5|-000000002.5]"
"[%.*g|%.*G|%+.*h|%012.*H]" [-1,1.5e+300,-1,1.5e+300,-1,1.5e+300,-1,1.5e+300]
  = "[1.5e+300|1.5E+300|+1.5e+300|00001.5E+300]"
"[%.*f]" [-1,1.5]
  ValueError: Precision -1 is only supported for %g, %G, %h and %H
"[%.*s]" [-1,"abc"]
  ValueError: Precision -1 is only supported for %g, %G, %h and %H
"[%.*]" [-1]
  ArgumentCountError: 3 arguments are required, 2 given
"[%*d]" [-1,3]
  ValueError: Width must be between 0 and 2147483647
"[%*d]" [2147483648,3]
  ValueError: Width must be between 0 and 2147483647
"[%.*f]" [-2,1.5]
  ValueError: Precision must be between -1 and 2147483647
"[%*d]" [2,3]
  ValueError: Width must be an integer
"[%*d]" ["5",3]
  ValueError: Width must be an integer
"[%.*f]" [true,1.5]
  ValueError: Precision must be an integer
"[%*0$d]" [1,2]
  ValueError: Argument number specifier must be greater than zero and less than 2147483647
"[%*d]" [5]
  ArgumentCountError: 3 arguments are required, 2 given
"[%*3$d]" [5]
  ArgumentCountError: 4 arguments are required, 2 given
"[  x]"
The arguments array must contain 2 items, 1 given
