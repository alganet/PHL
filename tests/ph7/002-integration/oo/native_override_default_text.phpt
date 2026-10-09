--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A native parent's string default prints double-quoted in the variance fatal
--DESCRIPTION--
php prints an internal parent's declaration from its stub source, which
quotes every string default with double quotes; the signature table may
spell one either way.
--FILE--
<?php
class NopDoc extends DOMDocument { public function createElement($localName) {} }
echo "unreachable\n";
?>
--EXPECTF--
%ADeclaration of NopDoc::createElement($localName) must be compatible with DOMDocument::createElement(string $localName, string $value = "")%A
