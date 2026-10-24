--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
the printf family refuses a format in php's one pass: a bad specifier where it stands, a missing value at the end
--FILE--
<?php
/* The printf family is ONE left-to-right pass, refusals included. A bad
 * specifier is refused where the pass meets it, after the conversions before
 * it have run; a value the format is short of is only noted, the pass reads on
 * from that specifier's letter as plain text, and the count is raised at the
 * end -- so a later unknown specifier is the error, and a later conversion
 * still runs. A refused format writes nothing. */
set_error_handler(function ($n, $s) { echo "  warning: $s\n"; return true; });
class SpwTs { function __toString(): string { echo "  __toString ran\n"; return "t"; } }
function spwF($f, ...$a) {
    echo json_encode($f), "\n";
    try {
        $r = sprintf($f, ...$a);
        echo '  = ', json_encode($r), "\n";
    } catch (Throwable $e) {
        echo '  ', get_class($e), ': ', $e->getMessage(), "\n";
    }
}
spwF('%2$s%k', 'a');
spwF('%s%s%k', 'a');
spwF('%3$s%', 'a');
spwF('%5%%s', 'a');
spwF('%5$s%s', new SpwTs);
spwF('%d%k', NAN, 1);
spwF('%d%s%0$s', NAN);
spwF('%#5d', 1);
spwF('%-1$s', 'a');
spwF('%+1$d', 5);
spwF("%'x1\$5s", 'a');
spwF('%01$5s', 'a');
spwF('%1$-5s|', 'a');
spwF("%5'", 'a');
spwF('%', 'a');
spwF('%');
try { vsprintf('%s%k', []); } catch (ValueError $e) { echo 'vsprintf: ', $e->getMessage(), "\n"; }
try { printf('abc%s%k', 1, 2); } catch (ValueError $e) { echo '[printf wrote nothing] ', $e->getMessage(), "\n"; }
try { printf('abc%s%s', 1); } catch (ArgumentCountError $e) { echo '[printf wrote nothing] ', $e->getMessage(), "\n"; }
$spwD = opendir(__DIR__);
try { fprintf($spwD, '%d%s', NAN); } catch (ArgumentCountError $e) { echo '[fprintf asked nothing] ', $e->getMessage(), "\n"; }
var_dump(fprintf($spwD, '%d|', NAN));
closedir($spwD);
restore_error_handler();
?>
--EXPECT--
"%2$s%k"
  ValueError: Unknown format specifier "k"
"%s%s%k"
  ArgumentCountError: 4 arguments are required, 2 given
"%3$s%"
  ValueError: Missing format specifier at end of string
"%5%%s"
  ArgumentCountError: 3 arguments are required, 2 given
"%5$s%s"
  __toString ran
  ArgumentCountError: 6 arguments are required, 2 given
"%d%k"
  warning: The float NAN is not representable as an int, cast occurred
  ValueError: Unknown format specifier "k"
"%d%s%0$s"
  warning: The float NAN is not representable as an int, cast occurred
  ValueError: Argument number specifier must be greater than zero and less than 2147483647
"%#5d"
  ValueError: Unknown format specifier "#"
"%-1$s"
  ValueError: Unknown format specifier "$"
"%+1$d"
  ValueError: Unknown format specifier "$"
"%'x1$5s"
  ValueError: Unknown format specifier "$"
"%01$5s"
  = "    a"
"%1$-5s|"
  = "a    |"
"%5'"
  ValueError: Unknown format specifier "'"
"%"
  ValueError: Missing format specifier at end of string
"%"
  ArgumentCountError: 2 arguments are required, 1 given
vsprintf: The arguments array must contain 2 items, 0 given
[printf wrote nothing] Unknown format specifier "k"
[printf wrote nothing] 3 arguments are required, 2 given
  warning: The float NAN is not representable as an int, cast occurred
[fprintf asked nothing] 4 arguments are required, 3 given
  warning: The float NAN is not representable as an int, cast occurred
  warning: fprintf(): Stream is not writable
int(2)
