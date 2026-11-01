--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
strip_tags() takes a scalar or a stringable object as its string and its allowed tags
--FILE--
<?php
class Snippet {
    public function __construct(private string $html) {}
    public function __toString(): string { return $this->html; }
}
var_dump(strip_tags(404));
var_dump(strip_tags(2.5));
var_dump(strip_tags(true));
var_dump(strip_tags(new Snippet("<p>Hello <em>there</em></p>")));
var_dump(strip_tags("<p>a</p><em>b</em>", new Snippet("<em>")));
var_dump(strip_tags("<1>a</1><b>c</b>", 1));
--EXPECT--
string(3) "404"
string(3) "2.5"
string(1) "1"
string(11) "Hello there"
string(11) "a<em>b</em>"
string(2) "ac"
