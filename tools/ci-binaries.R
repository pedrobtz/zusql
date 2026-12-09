# Run by r-actions' `pre-install` input before each R-devel Linux leg installs
# the dependencies: those legs would build the Suggests from source (5 minutes
# on clang23 in the Stage 0 pull request). cran.r-universe.dev carries Linux
# binaries of CRAN's releases for R-devel; pak keeps an installed package that
# satisfies DESCRIPTION, so the install that follows leaves them alone.
if (R.version$status != "Under development (unstable)" ||
    Sys.info()[["sysname"]] != "Linux") quit(save = "no")
os <- readLines("/etc/os-release")
codename <- sub(".*=", "", grep("^VERSION_CODENAME=", os, value = TRUE))
rv <- paste(R.version$major, sub("[.].*", "", R.version$minor), sep = ".")
repo <- sprintf("https://cran.r-universe.dev/bin/linux/%s-%s/%s/",
                codename, R.version$arch, rv)
pkgs <- c("testthat", "withr", "knitr", "rmarkdown", "RSQLite", "zujson")
install.packages(pkgs, repos = c(repo, getOption("repos")))
