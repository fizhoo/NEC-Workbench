# NEC Workbench website

The source of necworkbench.fizhoo.com: a home page with screenshots and download links,
and the user guide, NEC card support and validation reference as web pages, built from
this repository's `docs/`. No JavaScript, no database, no outside fonts or trackers.

This folder holds what the site is built from: `build.py`, `templates/`, `assets/` and
`apache/`. The built site is not kept in the repository; `build.py` writes it to the
folder given by `--out`.

## Put it online (first time)

DNS: an A record for `necworkbench.fizhoo.com` pointing at the server, and ports 80 and
443 reaching it. Then on the server (Ubuntu or Debian with Apache):

```sh
sudo apt update
sudo apt install -y git python3 pandoc rsync certbot python3-certbot-apache

cd ~
git clone https://github.com/fizhoo/NEC-Workbench.git
cd ~/NEC-Workbench

python3 site/build.py --repo ~/NEC-Workbench --version 0.1.0-alpha.5 \
    --out ~/necworkbench-public --site-url https://necworkbench.fizhoo.com

sudo mkdir -p /var/www/necworkbench
sudo rsync -a --delete ~/necworkbench-public/ /var/www/necworkbench/

sudo cp site/apache/necworkbench.conf /etc/apache2/sites-available/
sudo a2enmod headers expires deflate
sudo a2ensite necworkbench
sudo apache2ctl configtest && sudo systemctl reload apache2

sudo certbot --apache -d necworkbench.fizhoo.com --redirect
```

Certbot adds the HTTPS site, redirects plain http to it, and renews the certificate
on its own.

## Update it for a new release

```sh
cd ~/NEC-Workbench && git pull
python3 site/build.py --repo ~/NEC-Workbench --version 0.1.0-alpha.5 \
    --out ~/necworkbench-public --site-url https://necworkbench.fizhoo.com
sudo rsync -a --delete ~/necworkbench-public/ /var/www/necworkbench/
```

`--version` is shown on the pages, and the download buttons go to that release on
GitHub, so build with a version that has been released. To make the online docs match a
release exactly, check out its tag (`git checkout v0.1.0-alpha.5`) before building, and
`git checkout main` afterwards.

New screenshots are optional: replace the files in `site/assets/img/` with the same
names and rebuild.

## Licences

The fonts are Atkinson Hyperlegible and Barlow Condensed, both under the SIL Open Font
License (copies in `assets/fonts/`). The screenshots are of NEC Workbench itself.
