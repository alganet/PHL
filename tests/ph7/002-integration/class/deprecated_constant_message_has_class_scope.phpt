--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A deprecated class constant's message is a constant expression of its class
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
class Policy {
    #[\Deprecated(self::OLD)]
    public const OLD = "use NEW";
    #[\Deprecated]
    public const PLAIN = "plain";
    #[\Deprecated(self::PLAIN)]
    public const CHAINED = 1;
    #[\Deprecated(message: self::PLAIN . "!", since: "2.0")]
    public const NAMED = 2;
}
echo Policy::OLD, "\n", Policy::CHAINED, "\n", Policy::NAMED, "\n";
set_error_handler(function (int $no, string $str) {
    throw new ErrorException($str, 0, $no);
});
foreach (['OLD', 'CHAINED'] as $name) {
    try {
        constant("Policy::$name");
        echo "no notice for $name\n";
    } catch (ErrorException $e) {
        echo "caught: ", $e->getMessage(), "\n";
    }
}
--EXPECTF--

Deprecated: Constant Policy::OLD is deprecated, use NEW in %s on line 12
use NEW

Deprecated: Constant Policy::PLAIN is deprecated in %s on line 7

Deprecated: Constant Policy::CHAINED is deprecated, plain in %s on line 12
1

Deprecated: Constant Policy::PLAIN is deprecated in %s on line 9

Deprecated: Constant Policy::NAMED is deprecated since 2.0, plain! in %s on line 12
2
caught: Constant Policy::OLD is deprecated, use NEW
caught: Constant Policy::PLAIN is deprecated
