--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
sprintf() writes a '+' over the first letter of NaN and INF in a zero-padded '+' field
--FILE--
<?php
/* NaN, INF and -INF ignore a width and a precision, but php's "sign in front
 * of the zero padding" rule still runs on them: right-aligned with '+' and a
 * '0' pad, the sign is written OVER the first letter -- "+aN", "+NF". -INF
 * keeps its own '-', and a left-aligned or space-padded field is untouched. */
foreach ([NAN, INF, -INF] as $sfV) {
    foreach (['%+05f', '%+f', '%05f', '%+010.2F', '%+05e', '%+05G', "%+'05f", "%'*+6f", '%-+05f', '%+ 5f', '%1$+05f'] as $sfF) {
        echo json_encode($sfF), ' ', json_encode(sprintf("[$sfF]", $sfV)), "\n";
    }
}
?>
--EXPECT--
"%+05f" "[+aN]"
"%+f" "[NaN]"
"%05f" "[NaN]"
"%+010.2F" "[+aN]"
"%+05e" "[+aN]"
"%+05G" "[+aN]"
"%+'05f" "[+aN]"
"%'*+6f" "[NaN]"
"%-+05f" "[NaN]"
"%+ 5f" "[NaN]"
"%1$+05f" "[+aN]"
"%+05f" "[+NF]"
"%+f" "[INF]"
"%05f" "[INF]"
"%+010.2F" "[+NF]"
"%+05e" "[+NF]"
"%+05G" "[+NF]"
"%+'05f" "[+NF]"
"%'*+6f" "[INF]"
"%-+05f" "[INF]"
"%+ 5f" "[INF]"
"%1$+05f" "[+NF]"
"%+05f" "[-INF]"
"%+f" "[-INF]"
"%05f" "[-INF]"
"%+010.2F" "[-INF]"
"%+05e" "[-INF]"
"%+05G" "[-INF]"
"%+'05f" "[-INF]"
"%'*+6f" "[-INF]"
"%-+05f" "[-INF]"
"%+ 5f" "[-INF]"
"%1$+05f" "[-INF]"
