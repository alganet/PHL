--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A use statement warns about its bare names before refusing a later one
--FILE--
<?php
use Foo, A\B, mixed;
?>
--EXPECTF--
%AWarning:%AThe use statement with non-compound name 'Foo' has no effect%A
%AWarning:%AThe use statement with non-compound name 'mixed' has no effect%A
%AFatal error:%ACannot use mixed as mixed because 'mixed' is a special class name%A
