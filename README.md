# CSE 220 Final Project
### Michael Wu

I modified the following files in `scarab/src/prefetcher`:

- pref_common.c
- pref_table.def

I added the following files to `scarab/src/prefetcher`:

- pref_ipstride.c
- pref_ipstride.h
- pref_ipstride.param.def
- pref_ipstride.param.h

I successfully compiled `scarab_c3a18fe` with these source code changes on my own machine.
Note that my source code changes add a new custom PC-indexed prefetcher, called IPSTRIDE (referred to in parameters as TYPE_IPSTRIDE). In my final presentation I referred to this prefetcher as PCSTRIDE, since I felt IPSTRIDE was not as clear.

`lab4exp.json` is a descriptor file for a `scarab-infra` simulation. It contains two configurations, the baseline `golden_cove` config and my custom final project configuration `pref_final_design`.
The `root_dir`, `application_dir`, `scarab_path`, and `traces_dir` fields of the .json file are configured to my local machine.
Also, note that the `binary` field for the custom configuration `pref_final_design` is set to `null`, so that `./sci --build-scarab` will compile a new binary with my source code changes.
