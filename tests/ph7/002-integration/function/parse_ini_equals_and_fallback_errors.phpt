--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
parse_ini_string() names an = after a value, and a one-byte name before :-, the way php's scanner does
--FILE--
<?php
function t($s, $m = INI_SCANNER_NORMAL) {
    echo json_encode($s), " $m: "; $r = @parse_ini_string($s, true, $m);
    echo json_encode($r), ' ', error_get_last()['message'] ?? '-', "\n"; error_clear_last();
}
echo "-> an = ends the value; after a complete one it is the unexpected token\n";
foreach (["a==", "a=b=", "a = = b", "a=1=2", "a=\"x\"=", "a='x'=", "a=(1)=", "a=b\nc==d", "a=\"x=y\"", "a='x=y'", "a[k]==", "[s]\na=b=", "a=   ="] as $s) t($s);
foreach (["a=TRUE=", "a=null="] as $s) foreach ([INI_SCANNER_NORMAL, INI_SCANNER_TYPED, INI_SCANNER_RAW] as $m) t($s, $m);
echo "-> where the value was not complete, it is END_OF_LINE\n";
foreach (["a=1 |=", "a=~=", "a=!=", "a=(1=", "a=(="] as $s) t($s);
echo "-> a one-byte variable name right before :- is a syntax error\n";
putenv('PHLINIAB=env'); putenv('X=ex');   // (Windows names fold case: no unset row may be spelled x)
foreach (['a=${x:-y}', 'a=${X:-y}', 'a=${x:-}', 'a=${x:-y', 'a=${ :-y}', 'a=${ab:-y}', 'a=${PHLINIAB:-y}', 'a=${q :-y}', 'a=${a:b:-y}', 'a="q${ab:-z}r"', 'a=${X}'] as $s) t($s);
--EXPECT--
-> an = ends the value; after a complete one it is the unexpected token
"a==" 0: false syntax error, unexpected '=' in Unknown on line 1

"a=b=" 0: false syntax error, unexpected '=' in Unknown on line 1

"a = = b" 0: false syntax error, unexpected '=' in Unknown on line 1

"a=1=2" 0: false syntax error, unexpected '=' in Unknown on line 1

"a=\"x\"=" 0: false syntax error, unexpected '=' in Unknown on line 1

"a='x'=" 0: false syntax error, unexpected '=' in Unknown on line 1

"a=(1)=" 0: false syntax error, unexpected '=' in Unknown on line 1

"a=b\nc==d" 0: false syntax error, unexpected '=' in Unknown on line 2

"a=\"x=y\"" 0: {"a":"x=y"} -
"a='x=y'" 0: {"a":"x=y"} -
"a[k]==" 0: false syntax error, unexpected '=' in Unknown on line 1

"[s]\na=b=" 0: false syntax error, unexpected '=' in Unknown on line 2

"a=   =" 0: false syntax error, unexpected '=' in Unknown on line 1

"a=TRUE=" 0: false syntax error, unexpected '=' in Unknown on line 1

"a=TRUE=" 2: false syntax error, unexpected '=' in Unknown on line 1

"a=TRUE=" 1: {"a":"TRUE="} -
"a=null=" 0: false syntax error, unexpected '=' in Unknown on line 1

"a=null=" 2: false syntax error, unexpected '=' in Unknown on line 1

"a=null=" 1: {"a":"null="} -
-> where the value was not complete, it is END_OF_LINE
"a=1 |=" 0: false syntax error, unexpected END_OF_LINE in Unknown on line 1

"a=~=" 0: false syntax error, unexpected END_OF_LINE in Unknown on line 1

"a=!=" 0: false syntax error, unexpected END_OF_LINE in Unknown on line 1

"a=(1=" 0: false syntax error, unexpected END_OF_LINE, expecting '^' or '|' or '&' or ')' in Unknown on line 1

"a=(=" 0: false syntax error, unexpected END_OF_LINE in Unknown on line 1

-> a one-byte variable name right before :- is a syntax error
"a=${x:-y}" 0: false syntax error, unexpected TC_FALLBACK, expecting TC_VARNAME in Unknown on line 1

"a=${X:-y}" 0: false syntax error, unexpected TC_FALLBACK, expecting TC_VARNAME in Unknown on line 1

"a=${x:-}" 0: false syntax error, unexpected TC_FALLBACK, expecting TC_VARNAME in Unknown on line 1

"a=${x:-y" 0: false syntax error, unexpected TC_FALLBACK, expecting TC_VARNAME in Unknown on line 1

"a=${ :-y}" 0: false syntax error, unexpected TC_FALLBACK, expecting TC_VARNAME in Unknown on line 1

"a=${ab:-y}" 0: {"a":"y"} -
"a=${PHLINIAB:-y}" 0: {"a":"env"} -
"a=${q :-y}" 0: {"a":"y"} -
"a=${a:b:-y}" 0: {"a":"y"} -
"a=\"q${ab:-z}r\"" 0: {"a":"qzr"} -
"a=${X}" 0: {"a":"ex"} -
