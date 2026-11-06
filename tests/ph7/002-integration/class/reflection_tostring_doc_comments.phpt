--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Reflection's __toString prints each element's doc comment before its head
--FILE--
<?php
/**
 * A class.
 */
class Documented {
    /** a constant */
    public const ANSWER = 42;
    /**
     * A property.
     */
    public int $count = 0;
    /** a static one */
    public static $shared;
    /**
     * A method.
     */
    public function run(): void {}
    public function plain() {}
}
/** an enum */
enum Suit {
    /** the first case */
    case Hearts;
    case Spades;
}
/** a function */
function helper() {}

$strip = fn($s) => preg_replace('/@@ .*$/m', '@@ FILE', $s);
echo $strip(new ReflectionClass('Documented'));
echo $strip(new ReflectionEnum('Suit'));
echo new ReflectionClassConstant('Documented', 'ANSWER');
echo new ReflectionProperty('Documented', 'count');
echo $strip(new ReflectionMethod('Documented', 'run'));
echo $strip(new ReflectionFunction('helper'));
echo new ReflectionEnumUnitCase('Suit', 'Hearts');
?>
--EXPECT--
/**
 * A class.
 */
Class [ <user> class Documented ] {
  @@ FILE

  - Constants [1] {
    /** a constant */
    Constant [ public int ANSWER ] { 42 }
  }

  - Static properties [1] {
    /** a static one */
    Property [ public static $shared = NULL ]
  }

  - Static methods [0] {
  }

  - Properties [1] {
    /**
     * A property.
     */
    Property [ public int $count = 0 ]
  }

  - Methods [2] {
    /**
     * A method.
     */
    Method [ <user> public method run ] {
      @@ FILE

      - Parameters [0] {
      }
      - Return [ void ]
    }

    Method [ <user> public method plain ] {
      @@ FILE
    }
  }
}
/** an enum */
Enum [ <user> enum Suit implements UnitEnum ] {
  @@ FILE

  - Enum cases [2] {
    /** the first case */
    Case Hearts
    Case Spades
  }

  - Constants [0] {
  }

  - Static properties [0] {
  }

  - Static methods [1] {
    Method [ <internal, prototype UnitEnum> static public method cases ] {

      - Parameters [0] {
      }
      - Return [ array ]
    }
  }

  - Properties [1] {
    Property [ public protected(set) readonly string $name ]
  }

  - Methods [0] {
  }
}
/** a constant */
Constant [ public int ANSWER ] { 42 }
/**
     * A property.
     */
Property [ public int $count = 0 ]
/**
     * A method.
     */
Method [ <user> public method run ] {
  @@ FILE

  - Parameters [0] {
  }
  - Return [ void ]
}
/** a function */
Function [ <user> function helper ] {
  @@ FILE
}
/** the first case */
Constant [ public Suit Hearts ] { Object }
