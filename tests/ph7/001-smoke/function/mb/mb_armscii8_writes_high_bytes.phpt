--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mb_scrub() and a cut mb_strimwidth() write ArmSCII-8 back through the encoder, so its doubled punctuation comes out as the high bytes
--FILE--
<?php
/* ArmSCII-8 holds five punctuation marks twice, and php's encoder writes the
 * HIGH byte for each. mb_scrub() is a conversion of the string to itself, and a
 * cut mb_strimwidth() is written back through the encoder, so both put those
 * bytes there even in valid input; a string that fits is handed back as is. */
$mbaStr = "a(),-.b";
foreach (['mb_scrub' => fn () => mb_scrub($mbaStr, 'ArmSCII-8'),
          'mb_convert_encoding' => fn () => mb_convert_encoding($mbaStr, 'ArmSCII-8', 'ArmSCII-8'),
          'mb_strimwidth cut' => fn () => mb_strimwidth($mbaStr, 0, 5, '', 'ArmSCII-8'),
          'mb_strimwidth marker' => fn () => mb_strimwidth($mbaStr, 1, 4, '-', 'ArmSCII-8'),
          'mb_strimwidth fits' => fn () => mb_strimwidth($mbaStr, 0, 50, '', 'ArmSCII-8'),
          'mb_substr' => fn () => mb_substr($mbaStr, 0, 4, 'ArmSCII-8'),
          'mb_scrub error' => fn () => mb_scrub("-\xFF(", 'ArmSCII-8'),
          'mb_scrub UTF-8' => fn () => mb_scrub("a(\xFF", 'UTF-8')] as $mbaLabel => $mbaFn) {
    echo str_pad($mbaLabel, 22), bin2hex($mbaFn()), "\n";
}
?>
--EXPECT--
mb_scrub              61a5a4abaca962
mb_convert_encoding   61a5a4abaca962
mb_strimwidth cut     61a5a4abac
mb_strimwidth marker  a5a4ab2d
mb_strimwidth fits    6128292c2d2e62
mb_substr             6128292c
mb_scrub error        ac3fa5
mb_scrub UTF-8        61283f
