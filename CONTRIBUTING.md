# Contributing to Enroute Flight Navigation

Thank you for your interest! Enroute is developed by a small team of volunteers in their
spare time, and help is very welcome.

## Talk to us first

Small fixes can go straight into a pull request. For anything larger, please open an
[issue](https://github.com/Akaflieg-Freiburg/enroute/issues) or a
[discussion](https://github.com/Akaflieg-Freiburg/enroute/discussions) before you write
much code. This applies in particular to

- new features,
- visible changes to the user interface, including colors and the map style,
- new dependencies.

Describe the problem that you want to solve and roughly how you would solve it. A sketch or
a screenshot helps a lot. We can then tell you early if somebody is already working on it,
or if we do not think that it fits the app.

If we also talk in person or by video, we summarize the result in the issue, so that
everybody can follow the decision.

## Changes to the user interface

Enroute is used in a cockpit, which is very different from using an app on the sofa. Please
read the [UX guidelines](doc/ux-guidelines.md) first. They end with a short checklist for
pull requests.

## Pull requests

- Start from the branch `develop`, and open the pull request against `develop`. The branch
  `main`, which GitHub selects by default, contains the released version.
- Do one thing per pull request. Several small pull requests are reviewed much faster than
  a big one.
- Say what the change does and why, and how you tested it. Add screenshots if the change is
  visible.
- Match the style of the surrounding code, and do not reformat lines that you do not change.
- Wrap all texts that the user sees in `qsTr()` or `tr()`, so that they can be translated.

## Building and testing

The [wiki](https://github.com/Akaflieg-Freiburg/enroute/wiki/Compilation-and-additional-cmake-targets)
explains how to build the app. Before you open a pull request, please check that these
commands succeed. Replace `build` with your build directory.

```shell
cmake --build build
cmake --build build --target all_qmllint
ctest --test-dir build --output-on-failure
```

The same checks run automatically for every pull request.

## What to expect

We look at every contribution, but we all have other jobs, and an answer can take several
weeks. Feel free to send a reminder if you have not heard from us for a month.

If we decline a change, we explain why, and what would have to be different. Not every good
idea fits the app: we put safety, reliability and simplicity before the number of features.

## License

Enroute is published under the [GNU General Public License](LICENSE), version 3 or later.
By contributing, you agree that your contribution is published under the same license.
