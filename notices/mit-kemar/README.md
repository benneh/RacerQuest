# MIT KEMAR measured headphone responses

Copyright 1994 MIT Media Laboratory. Measurements by **Bill Gardner and Keith Martin**.

Publisher and use terms: https://sound.media.mit.edu/resources/KEMAR.html

The publisher permits use without restrictions, conditional on citing these authors in research or commercial applications. This notice supplies attribution for RacerQuest's embedded measurement data. The dataset is separate from RacerQuest's AGPL code license.

Source archive: https://sound.media.mit.edu/resources/KEMAR/diffuse.zip

SHA256: `a48e73137390626ef1e45d1de6a4d98530c6aa570e71b40f7c4442241ed5fa22`

The archive contains 368 stereo, 128-sample, 44.1 kHz diffuse-field equalized impulse responses across fourteen elevation rings. The native table retains those samples and adds one symmetric midpoint at the back of the odd-sized 50-degree ring. Negative azimuth uses the ear-swapped measured counterpart. Processing resamples to the output rate, interpolates adjacent responses and smooths changes. Elevations below the measured -40-degree limit clamp to that ring.

Regenerate `native/kemar_data.hpp` with `python tools/generate_kemar.py PATH_TO_diffuse.zip`. Normal source builds use the embedded table and do not download data. Headphone processing is a generic VR presentation adaptation; it does not reproduce the proprietary A3D backend or provide personalized/near-field responses.
