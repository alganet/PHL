--TEST--
php://filter url-decodes each filter name after splitting the chain on |
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--FILE--
<?php
foreach (["string%2Erot13", "string.toupper%7Cstring.rot13", "string.toupper|string%2erot13", "string+rot13", "string.rot13%00junk", "read=string%2Etoupper"] as $f) {
  echo $f, " => ", var_export(@file_get_contents("php://filter/$f/resource=data:,Hello"), true), " | ", error_get_last()['message'] ?? '', "\n";
  error_clear_last();
}
?>
--EXPECT--
string%2Erot13 => 'Uryyb' | 
string.toupper%7Cstring.rot13 => 'Hello' | file_get_contents(): Unable to create filter (string.toupper|string.rot13)
string.toupper|string%2erot13 => 'URYYB' | 
string+rot13 => 'Hello' | file_get_contents(): Unable to create filter (string rot13)
string.rot13%00junk => 'Uryyb' | 
read=string%2Etoupper => 'HELLO' | 
