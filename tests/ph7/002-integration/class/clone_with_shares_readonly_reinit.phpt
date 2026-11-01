--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
clone()'s updates share each readonly property's one re-initialization
--FILE--
<?php
class Profile {
    public string $name {
        set {
            $this->name = $value;
            $this->slug = strtolower($value);
        }
    }
    public public(set) readonly string $slug;
    public public(set) readonly int $version;

    public function __construct() {
        $this->version = 1;
    }
    public function __clone() {
        $this->version = 2;
    }
}

$original = new Profile();
$copy = clone($original, ['name' => 'Alpha', 'version' => 3]);
var_dump($copy->slug, $copy->version);

try {
    clone($original, ['name' => 'Beta', 'slug' => 'manual']);
} catch (Error $e) {
    echo $e->getMessage(), "\n";
}
--EXPECT--
string(5) "alpha"
int(3)
Cannot modify readonly property Profile::$slug
