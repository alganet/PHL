--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A deprecated trait composed with an adaptation block is reported
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
#[\Deprecated]
trait Speaks { public function say() { return "speaks"; } }
#[\Deprecated("use Talks2")]
trait Talks { public function say() { return "talks"; } }
class Aliased {
    use Speaks { say as shout; }
}
class Resolved {
    use Speaks, Talks { Talks::say insteadof Speaks; }
}
if (true) {
    class Late {
        use Talks { say as protected quiet; }
    }
}
echo (new Aliased)->shout(), " ", (new Resolved)->say(), "\n";
--EXPECTF--

Deprecated: Trait Speaks used by Aliased is deprecated in %s on line 6

Deprecated: Trait Speaks used by Resolved is deprecated in %s on line 9

Deprecated: Trait Talks used by Resolved is deprecated, use Talks2 in %s on line 9

Deprecated: Trait Talks used by Late is deprecated, use Talks2 in %s on line 13
speaks talks
