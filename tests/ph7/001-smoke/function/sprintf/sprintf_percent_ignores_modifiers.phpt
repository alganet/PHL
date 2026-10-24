--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
sprintf() writes a bare % whatever modifiers come before it, and a modified one takes an argument
--FILE--
<?php
/* A bare `%%` writes a percent sign and takes no argument. A '%' reached
 * through a width, pad character, flag, precision or positional still writes
 * a bare '%' -- none of those pad it -- but it takes an argument slot, which
 * it ignores: "%5%%s" prints the SECOND argument. */
foreach (['%5%', '%-5%', '%05%', "%'*5%", '%+%', '%.3%', '%1$5%', '%03.1%', '%-+2%', '%%'] as $pcF) {
    echo json_encode($pcF), ' ', json_encode(sprintf("[$pcF|%s]", 'x', 'y')), "\n";
}
foreach ([['%5%%s', 'a', 'b'], ['%1$%%s', 'a'], ['%2$%|%s', 'a', 'b'], ['a%5%b%sc', 'x']] as $pcR) {
    try {
        echo json_encode(sprintf(...$pcR)), "\n";
    } catch (ArgumentCountError $pcE) {
        echo $pcE->getMessage(), "\n";
    }
}
echo json_encode(vsprintf('%5%%s', ['a', 'b'])), "\n";
try {
    vsprintf('%5%%s', ['a']);
} catch (ValueError $pcE) {
    echo $pcE->getMessage(), "\n";
}
?>
--EXPECT--
"%5%" "[%|y]"
"%-5%" "[%|y]"
"%05%" "[%|y]"
"%'*5%" "[%|y]"
"%+%" "[%|y]"
"%.3%" "[%|y]"
"%1$5%" "[%|x]"
"%03.1%" "[%|y]"
"%-+2%" "[%|y]"
"%%" "[%|x]"
"%b"
"%a"
"%|a"
3 arguments are required, 2 given
"%b"
The arguments array must contain 2 items, 1 given
