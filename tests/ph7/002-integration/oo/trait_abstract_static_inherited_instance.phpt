--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An inherited instance method may not satisfy a trait's abstract static one
--DESCRIPTION--
The trait's requirement is screened against the method that answers it, naming the class that declared that method.
--FILE--
<?php
trait TasT { abstract static function need(); }
class TasP { function need() {} }
class TasC extends TasP { use TasT; }
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Cannot make static method TasT::need() non static in class TasP in %s on line 3%A
