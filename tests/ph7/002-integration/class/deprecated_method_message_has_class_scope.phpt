--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A deprecated method's message is a constant expression of its class
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
class Base {
    protected const REASON = 'from the base class';
}
class Service extends Base {
    private const OWN = 'use run() instead';
    #[\Deprecated(parent::REASON)]
    public function old() {}
    #[\Deprecated(self::OWN, since: self::OWN === '' ? '0' : '3.1')]
    public static function legacy() {}
}
(new Service)->old();
Service::legacy();
--EXPECTF--

Deprecated: Method Service::old() is deprecated, from the base class in %s on line 12

Deprecated: Method Service::legacy() is deprecated since 3.1, use run() instead in %s on line 13
