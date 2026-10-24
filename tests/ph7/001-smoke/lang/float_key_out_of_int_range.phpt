--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
a float array key outside the int range is php's cast warning and the wrapped int key in every context
--FILE--
<?php
/* A float array key outside the int range is not the lossy conversion php
 * deprecates: it is the cast warning and the wrapped int key (INF is 0, 1e20 is
 * 7766279631452241920), in every context a key is read. */
set_error_handler(function ($n, $s) { echo "  warning: $s\n"; return true; });
foreach ([1e20, -1e20, INF, -INF] as $fkyK) {
    echo var_export($fkyK, true), "\n";
    $fkyA = [$fkyK => 'lit'];
    echo '  literal key ', var_export(array_key_first($fkyA), true), "\n";
    $fkyA[$fkyK] .= '+';
    echo '  compound ', var_export($fkyA, true), "\n";
    $fkyB = [];
    $fkyB[$fkyK] = 1;
    $fkyB[$fkyK]++;
    echo '  write/inc ', json_encode($fkyB), "\n";
    echo '  isset ', var_export(isset($fkyB[$fkyK]), true), ' ?? ', var_export($fkyB[$fkyK] ?? 'none', true), ' empty ', var_export(empty($fkyB[$fkyK]), true), "\n";
    echo '  array_key_exists ', var_export(array_key_exists($fkyK, $fkyB), true), "\n";
    unset($fkyB[$fkyK]);
    echo '  after unset ', json_encode($fkyB), "\n";
    [$fkyK => $fkyV] = [0 => 'z', 7766279631452241920 => 'w', -7766279631452241920 => 'n'];
    echo '  destructure ', var_export($fkyV, true), "\n";
}
restore_error_handler();
?>
--EXPECT--
1.0E+20
  warning: The float 1.0E+20 is not representable as an int, cast occurred
  literal key 7766279631452241920
  warning: The float 1.0E+20 is not representable as an int, cast occurred
  compound array (
  7766279631452241920 => 'lit+',
)
  warning: The float 1.0E+20 is not representable as an int, cast occurred
  warning: The float 1.0E+20 is not representable as an int, cast occurred
  write/inc {"7766279631452241920":2}
  isset   warning: The float 1.0E+20 is not representable as an int, cast occurred
true ??   warning: The float 1.0E+20 is not representable as an int, cast occurred
2 empty   warning: The float 1.0E+20 is not representable as an int, cast occurred
false
  array_key_exists   warning: The float 1.0E+20 is not representable as an int, cast occurred
true
  warning: The float 1.0E+20 is not representable as an int, cast occurred
  after unset []
  warning: The float 1.0E+20 is not representable as an int, cast occurred
  destructure 'w'
-1.0E+20
  warning: The float -1.0E+20 is not representable as an int, cast occurred
  literal key -7766279631452241920
  warning: The float -1.0E+20 is not representable as an int, cast occurred
  compound array (
  -7766279631452241920 => 'lit+',
)
  warning: The float -1.0E+20 is not representable as an int, cast occurred
  warning: The float -1.0E+20 is not representable as an int, cast occurred
  write/inc {"-7766279631452241920":2}
  isset   warning: The float -1.0E+20 is not representable as an int, cast occurred
true ??   warning: The float -1.0E+20 is not representable as an int, cast occurred
2 empty   warning: The float -1.0E+20 is not representable as an int, cast occurred
false
  array_key_exists   warning: The float -1.0E+20 is not representable as an int, cast occurred
true
  warning: The float -1.0E+20 is not representable as an int, cast occurred
  after unset []
  warning: The float -1.0E+20 is not representable as an int, cast occurred
  destructure 'n'
INF
  warning: The float INF is not representable as an int, cast occurred
  literal key 0
  warning: The float INF is not representable as an int, cast occurred
  compound array (
  0 => 'lit+',
)
  warning: The float INF is not representable as an int, cast occurred
  warning: The float INF is not representable as an int, cast occurred
  write/inc [2]
  isset   warning: The float INF is not representable as an int, cast occurred
true ??   warning: The float INF is not representable as an int, cast occurred
2 empty   warning: The float INF is not representable as an int, cast occurred
false
  array_key_exists   warning: The float INF is not representable as an int, cast occurred
true
  warning: The float INF is not representable as an int, cast occurred
  after unset []
  warning: The float INF is not representable as an int, cast occurred
  destructure 'z'
-INF
  warning: The float -INF is not representable as an int, cast occurred
  literal key 0
  warning: The float -INF is not representable as an int, cast occurred
  compound array (
  0 => 'lit+',
)
  warning: The float -INF is not representable as an int, cast occurred
  warning: The float -INF is not representable as an int, cast occurred
  write/inc [2]
  isset   warning: The float -INF is not representable as an int, cast occurred
true ??   warning: The float -INF is not representable as an int, cast occurred
2 empty   warning: The float -INF is not representable as an int, cast occurred
false
  array_key_exists   warning: The float -INF is not representable as an int, cast occurred
true
  warning: The float -INF is not representable as an int, cast occurred
  after unset []
  warning: The float -INF is not representable as an int, cast occurred
  destructure 'z'
