--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
namespace namespace; is refused: php does not take its own keyword as a namespace name
--FILE--
<?php
namespace namespace;
echo "unreachable\n";
?>
--EXPECTF--
%AFatal error:%ACannot use 'namespace' as namespace name in %s on line 2%A
