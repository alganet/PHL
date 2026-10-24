--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
nl2br() breaks before every newline, and only \r\n or \n\r counts as one
--FILE--
<?php
/* nl2br() writes a break before every line break, and only a pair of two
 * DIFFERENT newline bytes ("\r\n" or "\n\r") counts as one break. */
foreach (["a\nb", "a\r\nb", "a\n\rb", "a\n\nb", "a\r\rb", "a\r\n\r\nb", "a\n\r\nb", "\n", "\r\r\n", "x\n\n\n", "a\r\n\nb"] as $nlbS) {
    echo json_encode($nlbS), ' => ', json_encode(nl2br($nlbS)), ' ', json_encode(nl2br($nlbS, false)), "\n";
}
?>
--EXPECT--
"a\nb" => "a<br \/>\nb" "a<br>\nb"
"a\r\nb" => "a<br \/>\r\nb" "a<br>\r\nb"
"a\n\rb" => "a<br \/>\n\rb" "a<br>\n\rb"
"a\n\nb" => "a<br \/>\n<br \/>\nb" "a<br>\n<br>\nb"
"a\r\rb" => "a<br \/>\r<br \/>\rb" "a<br>\r<br>\rb"
"a\r\n\r\nb" => "a<br \/>\r\n<br \/>\r\nb" "a<br>\r\n<br>\r\nb"
"a\n\r\nb" => "a<br \/>\n\r<br \/>\nb" "a<br>\n\r<br>\nb"
"\n" => "<br \/>\n" "<br>\n"
"\r\r\n" => "<br \/>\r<br \/>\r\n" "<br>\r<br>\r\n"
"x\n\n\n" => "x<br \/>\n<br \/>\n<br \/>\n" "x<br>\n<br>\n<br>\n"
"a\r\n\nb" => "a<br \/>\r\n<br \/>\nb" "a<br>\r\n<br>\nb"
