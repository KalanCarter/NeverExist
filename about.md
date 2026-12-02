# NeverExist

NeverExist adds three rules to the **Template Only** control in the Geometry Dash editor. Use them to control where a Smart Template can match.

- **MustExist** requires a matching object in the marked position.
- **NeverExist** requires the marked position to be empty. Every NeverExist position must be empty for the template to match.
- **MaybeExist** allows the marked position to be empty or occupied.

NeverExist and MaybeExist have red and orange marker art in the editor and Smart Template Browser. Saving a level records those states in a level header. When someone opens the shared level in the editor with NeverExist installed, the mod restores the states. The separate Smart Template Browser library stays on your device. The server upload and download round trip has yet to be verified.

Supports Geometry Dash **2.2091** on **Windows x64**. The custom colors use the NeverExist-modified GameSheet02 atlases. Use the Geode launch with the old standalone NeverExist injector disabled.
