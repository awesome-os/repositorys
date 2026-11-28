# What are OperatingSystem Kernel Bindings?
They are simple kernel bus or entrypoint interfaces bound to the b8g-abi which is versioned in it self you do never need to handle that B8G-Microkernel is a Universal Abi Based RAM Structure so he works even in userspace.

## Wh do OperatingSystem Kernel Bindings existing?
To hook easy into a existing Kernel Infrastructure and reuse the drivers if needed or harden it or simple integrate interop with it on the baremetal kernel level directly and bypass the operating system which puts additional scheduling and logic on the hardware to share it with users.

Normal Legacy Software Talks to the OperatingSystem that talks with its Kernel Implementation then sooner or later gives you a response if you want high performance you direct talk to the Operating System Kernel 

but we do diffrent we build a new internal kernel and use that. We are in Fact a VM/SANDBOX Hyperscaler like Proxmox, Vmware, Quemu, Kvm, HyperV .....

## Where is that Kernel?
it is directly ../kernel/b8g-abi.h