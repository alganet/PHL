--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mb_encode_mimeheader() refuses UTF7-IMAP, an encoding with no MIME name
--FILE--
<?php
foreach (['UTF7-IMAP', 'utf7-imap', 'UTF-7', 'UTF-8'] as $e) {
    try { var_dump(mb_encode_mimeheader("abc", $e, "Q")); }
    catch (\ValueError $x) { echo $x->getMessage(), "\n"; }
}
--EXPECT--
mb_encode_mimeheader(): Argument #2 ($charset) "UTF7-IMAP" cannot be used for MIME header encoding
mb_encode_mimeheader(): Argument #2 ($charset) "utf7-imap" cannot be used for MIME header encoding
string(3) "abc"
string(3) "abc"
