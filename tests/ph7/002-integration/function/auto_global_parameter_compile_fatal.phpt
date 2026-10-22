--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A parameter named after an auto-global is a compile error, in any kind of signature -- an interface method here, which never runs -- and php asks it before the redefinition rule
--FILE--
<?php
echo "never printed: this is a compile error\n";
interface Handler {
    public function handle($request, $_POST, $_POST);
}
--EXPECTF--
PHP Fatal error:  Cannot re-assign auto-global variable _POST in %s on line 4
Stack trace:
#0 {main}
